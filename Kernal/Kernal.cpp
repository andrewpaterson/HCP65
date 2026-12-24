#include <string.h>
#include "BaseLib/FatFile.h"
#include "BaseLib/BankMallocator.h"
#include "KernalDevices.h"
#include "KernalScheduler.h"
#include "KernalProcess.h"
#include "Kernal.h"
#include "KernalDriver.h"
#include "KernalDriverLoader.h"
#include "KernalMemory.h"
#include "KernalCopier.h"
#include "KernalStartUp.h"
#include "KernalConsole.h"
#include "KernalScreen.h"
#include "KernalInterrupts.h"
#include "KernalProcessors.h"
#include "KernalClock.h"
#include "KernalVolumes.h"


//Libc65's heap.
extern CBankMallocator	gcHeap;

//Where the linker put the late code (CAsm65Linker::SetLate): __late_start and __late_end.
extern "C" uint8		_late_start;
extern "C" uint8		_late_end;

//The seldom code's trampolines (CAsm65Linker::SetSeldom): __seldom_trampolines and __seldom_trampolines_end, a jml
//each whose operand is a place's offset in the module.  The sizes are Assembler65Lib's ASM65_SELDOM_* (Asm65Linker.h,
//which the kernal doesn't include).
extern "C" uint8		_seldom_trampolines;
extern "C" uint8		_seldom_trampolines_end;
#define KERNAL_SELDOM_TRAMPOLINE_BYTES	4	//ASM65_SELDOM_TRAMPOLINE_BYTES: a jml,
#define KERNAL_SELDOM_OPERAND			1	//then (ASM65_SELDOM_OPERAND) its 3 byte operand.

uint32	guiKernalSeldom;


//////////////////////////////////////////////////////////////////////////
//
// Loads the driver of each present board that has none, if its device ROM
// names one, from the SD card's \OS\Drivers.
//
//////////////////////////////////////////////////////////////////////////
static void KernalLoadDrivers(void)
{
	SKernalDeviceROM*	psROM;
	uint16				uiSlot;
	uint16				uiResult;

	for (uiSlot = 0; uiSlot < KERNAL_NUM_DEVICE_SLOTS; uiSlot++)
	{
		psROM = gasKernalDevices[uiSlot].psROM;
		if (psROM && (psROM->szDriverFile[0] != '\0') && !KernalGetDriver(uiSlot))
		{
			uiResult = KernalLoadDriver(uiSlot);
			if (uiResult == KERNAL_LOAD_SUCCESS)
			{
				gsKernalStatus.uiLoadedDrivers |= (uint32)1 << uiSlot;
			}
			else
			{
				gsKernalStatus.uiDriverError = uiResult;
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// STARTUP.TXT's settings, the lines after its first in szText: each
// without the spaces around it, and KERNAL_STARTUP_CONSOLE_UART sets
// *pbConsoleUART.
//
//////////////////////////////////////////////////////////////////////////
static void KernalReadSettings(const char* szText, bool* pbConsoleUART)
{
	const char*	pc;
	uint16		uiLength;

	pc = szText;
	while ((*pc != '\0') && (*pc != '\n'))
	{
		pc++;
	}
	while (*pc != '\0')
	{
		while ((*pc == '\n') || (*pc == '\r') || (*pc == ' ') || (*pc == '\t'))
		{
			pc++;
		}
		uiLength = 0;
		while ((pc[uiLength] != '\0') && (pc[uiLength] != '\r') && (pc[uiLength] != '\n'))
		{
			uiLength++;
		}
		while ((uiLength > 0) && ((pc[uiLength - 1] == ' ') || (pc[uiLength - 1] == '\t')))
		{
			uiLength--;
		}
		if ((uiLength == strlen(KERNAL_STARTUP_CONSOLE_UART)) && (memcmp(pc, KERNAL_STARTUP_CONSOLE_UART, uiLength) == 0))
		{
			*pbConsoleUART = true;
		}
		while ((*pc != '\0') && (*pc != '\n'))
		{
			pc++;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The start up program and its arguments: STARTUP.TXT's first line, a
// path and then (after spaces) its arguments to the line's end, or
// KERNAL_DEFAULT_STARTUP and none without the file.  szPath holds
// KERNAL_STARTUP_LENGTH, szArguments KERNAL_STARTUP_LENGTH + 1: arguments
// as long as KERNAL_COMMAND_LINE_SIZE are kept so, for KernalCreateProcess
// to refuse, not cut.  The lines
// after it are settings, one a line: KERNAL_STARTUP_CONSOLE_UART sets
// *pbConsoleUART (the console's text goes to the UART as well).  Anything
// else is ignored.  A seldom entry (Kernal.h).
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE void KernalReadStartUp(char* szPath, char* szArguments, bool* pbConsoleUART)
{
	CFatFile	cFile;
	char		szLine[KERNAL_STARTUP_READ];
	lsize		uiRead;
	char*		pc;
	uint16		uiLength;

	strcpy(szPath, KERNAL_DEFAULT_STARTUP);
	szArguments[0] = '\0';
	*pbConsoleUART = false;
	if (KernalOpenOn(&cFile, &gcKernalVolume, KERNAL_STARTUP_FILE, FAT_FILE_ACCESS_READ) != FAT_SUCCESS)
	{
		return;
	}
	uiRead = 0;
	if (cFile.Read((uint8*)szLine, KERNAL_STARTUP_READ - 1, &uiRead) != FAT_SUCCESS)
	{
		uiRead = 0;
	}
	cFile.Close();
	szLine[uiRead] = '\0';
	KernalReadSettings(szLine, pbConsoleUART);

	//The first line, without the spaces around it.
	pc = szLine;
	while ((*pc == ' ') || (*pc == '\t'))
	{
		pc++;
	}
	uiLength = 0;
	while ((pc[uiLength] != '\0') && (pc[uiLength] != '\r') && (pc[uiLength] != '\n') && (pc[uiLength] != ' ') && (pc[uiLength] != '\t'))
	{
		uiLength++;
	}
	if ((uiLength == 0) || (uiLength >= KERNAL_STARTUP_LENGTH))
	{
		return;
	}
	memcpy(szPath, pc, uiLength);
	szPath[uiLength] = '\0';

	pc += uiLength;
	while ((*pc == ' ') || (*pc == '\t'))
	{
		pc++;
	}
	uiLength = 0;
	while ((pc[uiLength] != '\0') && (pc[uiLength] != '\r') && (pc[uiLength] != '\n') && (uiLength < KERNAL_STARTUP_LENGTH))
	{
		uiLength++;
	}
	while ((uiLength > 0) && ((pc[uiLength - 1] == ' ') || (pc[uiLength - 1] == '\t')))
	{
		uiLength--;
	}
	memcpy(szArguments, pc, uiLength);
	szArguments[uiLength] = '\0';
}


//////////////////////////////////////////////////////////////////////////
//
// Reads \OS\OS2.SYS, the kernal's late code, to where it was linked to
// run.  It must be all of it: KERNAL_OS_SUCCESS, or what was wrong
// (KERNAL_OS_NOT_FOUND, _BAD_SIZE, _READ_FAILED).
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalLoadLate(void)
{
	CFatFile	cFile;
	uint32		uiSize;
	lsize		uiRead;
	bool		bRead;

	uiSize = (uint32)(&_late_end - &_late_start);
	if (KernalOpenOn(&cFile, &gcKernalVolume, KERNAL_LATE_FILE, FAT_FILE_ACCESS_READ) != FAT_SUCCESS)
	{
		return KERNAL_OS_NOT_FOUND;
	}
	if (cFile.Size() != uiSize)
	{
		cFile.Close();
		return KERNAL_OS_BAD_SIZE;
	}
	uiRead = 0;
	bRead = (cFile.Read(&_late_start, uiSize, &uiRead) == FAT_SUCCESS) && (uiRead == uiSize);
	cFile.Close();
	return bRead ? KERNAL_OS_SUCCESS : KERNAL_OS_READ_FAILED;
}


//////////////////////////////////////////////////////////////////////////
//
// The seldom code is at uiBase (KernalLoadSeldom): each trampoline's jml
// goes to its place there.  Once on each processor: MPU0 after loading
// it, a satellite (whose OS.SYS is the card's) when it starts.
//
//////////////////////////////////////////////////////////////////////////
void KernalFixSeldom(uint32 uiBase)
{
	uint8*	puiTrampoline;
	uint8*	puiOperand;
	uint32	uiTarget;

	guiKernalSeldom = uiBase;
	for (puiTrampoline = &_seldom_trampolines; puiTrampoline < &_seldom_trampolines_end; puiTrampoline += KERNAL_SELDOM_TRAMPOLINE_BYTES)
	{
		puiOperand = puiTrampoline + KERNAL_SELDOM_OPERAND;
		uiTarget = (uint32)puiOperand[0] | ((uint32)puiOperand[1] << 8) | ((uint32)puiOperand[2] << 16);
		uiTarget += uiBase;
		puiOperand[0] = (uint8)uiTarget;
		puiOperand[1] = (uint8)(uiTarget >> 8);
		puiOperand[2] = (uint8)(uiTarget >> 16);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The rest of the start up, once the late code is loaded: it is late code
// itself (a late entry: the linker places only what it, and KernalCopCall,
// lead to in OS2.SYS).  Starts the scheduler, loads each board's driver
// from \OS\Drivers, starts the pointer if a mouse is in MPU0's PS2
// Board's port 2 (CKernalScreen::TakePointer) and runs the start up
// program, with the console
// (CKernalConsole) behind its standard handles.  When the start up
// program ends, so do the processes still running.
//
//////////////////////////////////////////////////////////////////////////
extern "C" void KernalLate(void)
{
	char	szStartUp[KERNAL_STARTUP_LENGTH];
	char	szArguments[KERNAL_STARTUP_LENGTH + 1];
	bool	bConsoleUART;

	KernalInitScheduler();
	KernalDebugSlotTable();
	KernalCheckSatellites();
	KernalLoadDrivers();
	gcKernalConsole.Init();
	gcKernalScreen.Init();
	gcKernalScreen.TakePointer();

	KernalReadStartUp(szStartUp, szArguments, &bConsoleUART);
	gcKernalConsole.SetCopyToUART(bConsoleUART);
	gsKernalStatus.uiBootArguments = (uint16)strlen(szArguments);
	gsKernalStatus.uiBootResult = KernalRunExecutable(szStartUp, szArguments, &gsKernalStatus.uiExitCode);
	KernalEndAllProcesses();
	gcKernalConsole.Finish();
	gsKernalStatus.uiHeapPeak = (uint32)gcHeap.PeakBytes();
	gsKernalStatus.uiMainHeapPeak = KernalMainHeapPeak();
	gsKernalStatus.uiState = (gsKernalStatus.uiBootResult == KERNAL_PROCESS_EXITED) ? KERNAL_STATE_BOOT_EXITED : KERNAL_STATE_BOOT_FAILED;
}


//////////////////////////////////////////////////////////////////////////
//
// OS.SYS's main: the boot loader jumped to it (Start.asm), in kernel mode,
// native, with interrupts disabled, and the start up has initialised its
// globals.  Starts the devices and the SD card again, then loads the late
// code and the seldom code (which the satellites share), starts MPU1 and
// MPU2 on Mainboard Full and goes on in the late code (KernalLate).  On MPU1 or MPU2 it is a satellite's kernal
// (KernalProcessors.h): its boot loader put the late code in place.
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	uint16	uiResult;

	if (KernalProcessorNumber() != 0)
	{
		KernalSatellite();
		return 0;
	}
	if (!KernalStartUp())
	{
		return 1;
	}
	KernalClockInit();
	KernalInitCopier();
	uiResult = KernalLoadLate();
	if (uiResult != KERNAL_OS_SUCCESS)
	{
		gsKernalStatus.uiBootResult = uiResult;
		gsKernalStatus.uiState = KERNAL_STATE_NO_LATE;
		return 1;
	}
	uiResult = KernalLoadSeldom();
	if (uiResult != KERNAL_LOAD_SUCCESS)
	{
		gsKernalStatus.uiBootResult = uiResult;
		gsKernalStatus.uiState = KERNAL_STATE_NO_SELDOM;
		return 1;
	}
	if (KernalStartSatellites())
	{
		KernalSetInterruptHandler(KERNAL_PROCESSOR_DEVICE_SLOT, KernalRequestInterrupt, NULL, NULL, true);
	}
	KernalLate();
	return 0;
}

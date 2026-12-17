#include <string.h>
#include "HCP65.h"
#include "HCP65DebugPort.h"


#if (HCP65_DEBUG_NAME_SIZE != DEBUG_PROCESS_NAME_SIZE) || (HCP65_DEBUG_NAME_SIZE != DEBUG_MODULE_NAME_SIZE)
#error The names in debug messages are copied whole into the names of processes and drivers.
#endif


//////////////////////////////////////////////////////////////////////////
//
// pcHCP65 is the machine it stops and fills the banks of.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugPort::Init(CHCP65* pcHCP65)
{
	mpcHCP65 = pcHCP65;
	memset(mabRunning, 0, sizeof(mabRunning));
	memset(maszRunning, 0, sizeof(maszRunning));
	mbWatching = false;
	masEvents.Init();
	masDrivers.Init();
	mbSeldom = false;
	memset(&msSeldom, 0, sizeof(msSeldom));
	mbSeldomEvent = false;
	mbSlots = false;
	muiPointerPlace = 0;
	mbPointerShown = false;
	memset(&msSlots, 0, sizeof(msSlots));
	masDriverEvents.Init();
	masCoprocessors.Init();
	masCoprocessorEvents.Init();
	mbDriversCleared = false;
	mbBreak = false;
	muiBreakProcess = 0;
	muiBreakAddress = 0;
	mbFinished = false;
	miFinishedExitCode = 0;
	muiCopierProcess = 0;
	memset(mauiStackCanary, 0, sizeof(mauiStackCanary));
	mbStackOverflow = false;
	memset(&msStackOverflow, 0, sizeof(msStackOverflow));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugPort::Kill(void)
{
	masCoprocessorEvents.Kill();
	masCoprocessors.Kill();
	masDriverEvents.Kill();
	masDrivers.Kill();
	masEvents.Kill();
	mpcHCP65 = NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The machine's reset: the kernal starts again, so the drivers it loaded
// and its seldom code are gone.  While watched that is an event if there
// were any.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugPort::Reset(void)
{
	if (mbWatching && ((masDrivers.NumElements() > 0) || mbSeldom))
	{
		mbDriversCleared = true;
	}
	mbSeldom = false;
	mbSeldomEvent = false;
	mbSlots = false;
	muiPointerPlace = 0;
	mbPointerShown = false;
	masDrivers.ReInit();
	masDriverEvents.ReInit();
	ClearCoprocessors();
	mbFinished = false;
	muiCopierProcess = 0;
	memset(mauiStackCanary, 0, sizeof(mauiStackCanary));
}


//////////////////////////////////////////////////////////////////////////
//
// The module the kernal's message psMessage says it put (a driver, or the
// seldom code): its slot, place, size and file.
//
//////////////////////////////////////////////////////////////////////////
static void HCP65DebugPortModule(SHCP65DebugMessage* psMessage, SHCP65DebugDriver* psDest)
{
	psDest->uiSlot = (uint8)psMessage->uiValue;
	psDest->uiAddress = psMessage->uiAddress;
	psDest->uiSize = psMessage->uiSize;
	memcpy(psDest->szName, psMessage->szName, DEBUG_MODULE_NAME_SIZE);
	psDest->szName[DEBUG_MODULE_NAME_SIZE - 1] = '\0';
}


//////////////////////////////////////////////////////////////////////////
//
// A message from the kernal.  A command it doesn't know is ignored.  A
// failed check is answered in the message (HCP65_DEBUG_WATCHED).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugPort::Tell(SHCP65DebugMessage* psMessage)
{
	switch (psMessage->uiCommand)
	{
	case HCP65_DEBUG_STARTED:
	case HCP65_DEBUG_ENDED:
		TellProcess(psMessage);
		mpcHCP65->RemapChanged();
		break;
	case HCP65_DEBUG_BANK:
		mpcHCP65->FillMainMemoryBank(psMessage->uiValue);
		mpcHCP65->RemapChanged();
		break;
	case HCP65_DEBUG_DRIVER:
		TellDriver(psMessage);
		break;
	case HCP65_DEBUG_SELDOM:
		mbSeldom = true;
		HCP65DebugPortModule(psMessage, &msSeldom);
		if (mbWatching)
		{
			mbSeldomEvent = true;
			mpcHCP65->StopRun();
		}
		break;
	case HCP65_DEBUG_COPROCESSOR:
		TellCoprocessor(psMessage);
		break;
	case HCP65_DEBUG_COPIER:
		muiCopierProcess = psMessage->uiValue;
		break;
	case HCP65_DEBUG_STACK:
		mauiStackCanary[psMessage->uiValue] = (uint16)psMessage->uiAddress;
		break;
	case HCP65_DEBUG_SLOTS:
		mbSlots = true;
		msSlots.uiTable = psMessage->uiAddress;
		msSlots.uiRunning = psMessage->uiSize;
		msSlots.uiEntrySize = psMessage->uiExitCode;
		msSlots.uiEntries = psMessage->uiValue;
		memcpy(&msSlots.sLayout, psMessage->szName, sizeof(SHCP65DebugSlots));
		break;
	case HCP65_DEBUG_POINTER:
		muiPointerPlace = psMessage->uiAddress;
		mbPointerShown = psMessage->uiValue != 0;
		break;
	case HCP65_DEBUG_BREAK:
		if (mbWatching)
		{
			psMessage->uiExitCode = HCP65_DEBUG_WATCHED;
			mbBreak = true;
			muiBreakProcess = psMessage->uiValue;
			muiBreakAddress = psMessage->uiAddress;
			mpcHCP65->StopRun();
		}
		break;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A process started (it is running, with the message's name) or ended.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugPort::TellProcess(SHCP65DebugMessage* psMessage)
{
	SHCP65DebugPortEvent*	psEvent;
	uint8					uiProcess;
	bool					bStarted;

	uiProcess = psMessage->uiValue;
	bStarted = psMessage->uiCommand == HCP65_DEBUG_STARTED;
	mauiStackCanary[uiProcess] = 0;
	if (bStarted)
	{
		mabRunning[uiProcess] = true;
		memcpy(maszRunning[uiProcess], psMessage->szName, DEBUG_PROCESS_NAME_SIZE);
		maszRunning[uiProcess][DEBUG_PROCESS_NAME_SIZE - 1] = '\0';
	}

	if (mbWatching)
	{
		psEvent = masEvents.Push();
		psEvent->eEvent = bStarted ? DPE_Started : DPE_Ended;
		psEvent->sProcess.uiProcess = uiProcess;
		psEvent->sProcess.iExitCode = (int16)psMessage->uiExitCode;
		memcpy(psEvent->sProcess.szName, maszRunning[uiProcess], DEBUG_PROCESS_NAME_SIZE);
		if (bStarted)
		{
			mpcHCP65->StopRun();
		}
	}

	if (!bStarted)
	{
		mabRunning[uiProcess] = false;
		if (NumProcesses() == 0)
		{
			mbFinished = true;
			miFinishedExitCode = (int16)psMessage->uiExitCode;
		}
	}
	else
	{
		mbFinished = false;
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugPort::NumProcesses(void) const
{
	size	i;
	size	uiCount;

	uiCount = 0;
	for (i = 0; i < HCP65_NUM_PROCESSES; i++)
	{
		uiCount += mabRunning[i] ? 1 : 0;
	}
	return uiCount;
}


//////////////////////////////////////////////////////////////////////////
//
// The uiIndex'th running process, by ID.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::GetProcess(size uiIndex, SDebugProcess* psDest)
{
	size	i;

	for (i = 0; i < HCP65_NUM_PROCESSES; i++)
	{
		if (mabRunning[i])
		{
			if (uiIndex == 0)
			{
				psDest->uiProcess = (uint32)i;
				psDest->iExitCode = 0;
				memcpy(psDest->szName, maszRunning[i], DEBUG_PROCESS_NAME_SIZE);
				return true;
			}
			uiIndex--;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// While watched, processes started and ended are kept until taken; not
// watched, none are.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugPort::Watch(bool bWatch)
{
	mbWatching = bWatch;
	mbBreak = false;
	masEvents.ReInit();
	masDriverEvents.ReInit();
	masCoprocessorEvents.ReInit();
}


//////////////////////////////////////////////////////////////////////////
//
// The oldest event not taken.  False if there is none.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::TakeEvent(EDebugProcessEvent* peEvent, SDebugProcess* psDest)
{
	SHCP65DebugPortEvent*	psEvent;

	if (masEvents.NumElements() == 0)
	{
		return false;
	}
	psEvent = masEvents.Front();
	*peEvent = psEvent->eEvent;
	memcpy(psDest, &psEvent->sProcess, sizeof(SDebugProcess));
	masEvents.Pop();
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal loaded a driver: it is kept, and while watched it is an event
// and stops the Run before the driver's code runs.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugPort::TellDriver(SHCP65DebugMessage* psMessage)
{
	SHCP65DebugDriver*	psDriver;

	psDriver = masDrivers.Add();
	HCP65DebugPortModule(psMessage, psDriver);
	if (mbWatching)
	{
		masDriverEvents.Push(psDriver);
		mpcHCP65->StopRun();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The drivers the kernal loaded since the last reset, in load order.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugPort::NumDrivers(void) const
{
	return masDrivers.NumElements();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
SHCP65DebugDriver* CHCP65DebugPort::GetDriver(size uiIndex)
{
	return masDrivers.Get(uiIndex);
}


//////////////////////////////////////////////////////////////////////////
//
// The oldest driver loaded while watched that hasn't been taken.  False if
// there is none.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::TakeDriverEvent(SHCP65DebugDriver* psDest)
{
	if (masDriverEvents.NumElements() == 0)
	{
		return false;
	}
	masDriverEvents.Pop(psDest);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the kernal said uiProcess started and hasn't said it ended.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::IsProcessRunning(uint8 uiProcess) const
{
	return mabRunning[uiProcess];
}


//////////////////////////////////////////////////////////////////////////
//
// Where the kernal's slot table is since the last reset, NULL if it hasn't
// said.
//
//////////////////////////////////////////////////////////////////////////
const SHCP65DebugSlotTable* CHCP65DebugPort::GetSlots(void) const
{
	return mbSlots ? &msSlots : NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Where the kernal put its seldom code since the last reset, NULL if it
// hasn't.
//
//////////////////////////////////////////////////////////////////////////
SHCP65DebugDriver* CHCP65DebugPort::GetSeldom(void)
{
	return mbSeldom ? &msSeldom : NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The seldom code put while watched, if it hasn't been taken.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::TakeSeldomEvent(SHCP65DebugDriver* psDest)
{
	if (!mbSeldomEvent)
	{
		return false;
	}
	mbSeldomEvent = false;
	*psDest = msSeldom;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a reset dropped the drivers since this was last asked (while
// watched).  Taken before the drivers loaded since, which follow it.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::TakeDriversCleared(void)
{
	bool	bCleared;

	bCleared = mbDriversCleared;
	mbDriversCleared = false;
	return bCleared;
}


//////////////////////////////////////////////////////////////////////////
//
// A user mode write at uiAddress (the instruction's) with S uiS below
// uiProcess's stack canary, or into it: kept if none is waiting to be
// taken, and while watched a stop like a failed check's.  The canary is
// forgotten until the kernal tells it again (its next switch), so one
// overflow is one report.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugPort::StackOverflow(uint8 uiProcess, uint32 uiAddress, uint16 uiS)
{
	if (!mbStackOverflow)
	{
		mbStackOverflow = true;
		msStackOverflow.uiProcess = uiProcess;
		msStackOverflow.uiAddress = uiAddress;
		msStackOverflow.uiS = uiS;
		msStackOverflow.uiCanary = mauiStackCanary[uiProcess];
	}
	mauiStackCanary[uiProcess] = 0;
	if (mbWatching && !mbBreak)
	{
		mbBreak = true;
		muiBreakProcess = uiProcess;
		muiBreakAddress = uiAddress;
		mpcHCP65->StopRun();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The first stack overflow since the last taken, if there was one.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::TakeStackOverflow(SHCP65StackOverflow* psDest)
{
	if (!mbStackOverflow)
	{
		return false;
	}
	*psDest = msStackOverflow;
	mbStackOverflow = false;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The process that failed a check while watched, and the address of its
// break call (its own, in its memory).  False if none has since the last.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::TakeBreak(SDebugProcess* psProcess, uint32* puiAddress)
{
	if (!mbBreak)
	{
		return false;
	}
	mbBreak = false;
	psProcess->uiProcess = muiBreakProcess;
	psProcess->iExitCode = 0;
	memcpy(psProcess->szName, maszRunning[muiBreakProcess], DEBUG_PROCESS_NAME_SIZE);
	*puiAddress = muiBreakAddress;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether every process that ran has ended (and one has), and the exit
// code of the last to end, the start up program's, in *piExitCode (-1 for
// one that failed a check).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::HasFinished(int* piExitCode) const
{
	if (mbFinished)
	{
		*piExitCode = miFinishedExitCode;
	}
	return mbFinished;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether uiProcess is the process ID the kernal's copier runs as.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::IsCopier(uint8 uiProcess) const
{
	return (muiCopierProcess != 0) && (uiProcess == muiCopierProcess);
}


//////////////////////////////////////////////////////////////////////////
//
// A coprocessor was given a program, or reset or closed (an empty name).
// Its program replaces the one it had.  While watched it is an event,
// and a program given stops the Run before it runs, so a debugger can
// give it its breakpoints first.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugPort::TellCoprocessor(SHCP65DebugMessage* psMessage)
{
	SHCP65DebugCoprocessor	sCoprocessor;
	SHCP65DebugCoprocessor*	psCoprocessor;
	size					i;

	memset(&sCoprocessor, 0, sizeof(sCoprocessor));
	sCoprocessor.uiSlot = psMessage->uiValue;
	sCoprocessor.uiUnit = (uint8)psMessage->uiAddress;
	memcpy(sCoprocessor.szName, psMessage->szName, DEBUG_MODULE_NAME_SIZE);
	sCoprocessor.szName[DEBUG_MODULE_NAME_SIZE - 1] = '\0';
	for (i = 0; i < masCoprocessors.NumElements(); i++)
	{
		psCoprocessor = masCoprocessors.Get(i);
		if ((psCoprocessor->uiSlot == sCoprocessor.uiSlot) && (psCoprocessor->uiUnit == sCoprocessor.uiUnit))
		{
			masCoprocessors.RemoveAt(i);
			break;
		}
	}
	if (sCoprocessor.szName[0] != '\0')
	{
		masCoprocessors.Add(&sCoprocessor);
	}
	if (mbWatching)
	{
		masCoprocessorEvents.Push(&sCoprocessor);
		if (sCoprocessor.szName[0] != '\0')
		{
			mpcHCP65->StopRun();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The HCP65 was reset: no coprocessor runs a program.  While watched each
// that had one is an event.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugPort::ClearCoprocessors(void)
{
	SHCP65DebugCoprocessor*	psCoprocessor;
	size					i;

	masCoprocessorEvents.ReInit();
	for (i = 0; mbWatching && (i < masCoprocessors.NumElements()); i++)
	{
		psCoprocessor = masCoprocessors.Get(i);
		psCoprocessor->szName[0] = '\0';
		masCoprocessorEvents.Push(psCoprocessor);
	}
	masCoprocessors.ReInit();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugPort::NumCoprocessors(void) const							{ return masCoprocessors.NumElements(); }
SHCP65DebugCoprocessor* CHCP65DebugPort::GetCoprocessor(size uiIndex)	{ return masCoprocessors.SafeGet(uiIndex); }


bool CHCP65DebugPort::TakeCoprocessorEvent(SHCP65DebugCoprocessor* psDest)
{
	if (masCoprocessorEvents.NumElements() == 0)
	{
		return false;
	}
	masCoprocessorEvents.Pop(psDest);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the kernal shows its pointer, and has said where it is.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::IsPointerShown(void) const
{
	return mbPointerShown && (muiPointerPlace != 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Where the kernal's pointer is (x and y) and its count of the mouse's
// packets taken, read from the HCP65's MPU RAM where the kernal said it
// keeps them; false while it isn't shown, or it hasn't said.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugPort::GetPointerPlace(int* piX, int* piY, uint8* puiTaken)
{
	uint8*	puiPlace;

	if (!IsPointerShown())
	{
		return false;
	}
	puiPlace = mpcHCP65->MemoryAt(muiPointerPlace, true);
	if (!puiPlace || ((muiPointerPlace & 0xFFFF) > 0xFFFB))
	{
		return false;
	}
	*piX = (int16)(puiPlace[0] | (puiPlace[1] << 8));
	*piY = (int16)(puiPlace[2] | (puiPlace[3] << 8));
	*puiTaken = puiPlace[4];
	return true;
}

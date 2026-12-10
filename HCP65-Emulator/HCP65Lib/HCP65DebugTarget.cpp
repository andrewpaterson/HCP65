#include <stdio.h>
#include <string.h>
#include "HCP65DebugTarget.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::Init(CHCP65* pcHCP65)
{
	int		i;

	mpcHCP65 = pcHCP65;
	muiChosen = DEBUG_PROCESSOR_MAIN;
	mszTitle[0] = '\0';
	mszSpaceName[0] = '\0';
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		maiBoardWindows[i] = -1;
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::Kill(void)
{
	mpcHCP65 = NULL;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
const char* CHCP65DebugTarget::GetProcessorName(void) const	{ return "W65C816"; }
size CHCP65DebugTarget::NumAddressBits(void) const			{ return 24; }
size CHCP65DebugTarget::NumRegisters(void) const				{ return HCP65_DEBUG_NUM_REGISTERS; }


//////////////////////////////////////////////////////////////////////////
//
// The W65C816's registers, then the process ID (PID).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::GetRegister(size uiRegister, SDebugRegister* psDest)
{
	if (uiRegister == HCP65_DEBUG_REGISTER_PROCESS)
	{
		SetDebugRegister(psDest, "PID", 8, DRK_Value);
	}
	else
	{
		GetW65C816DebugRegister(uiRegister, psDest);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65DebugTarget::GetRegisterValue(size uiRegister)
{
	if (uiRegister == HCP65_DEBUG_REGISTER_PROCESS)
	{
		return (muiChosen == DEBUG_PROCESSOR_MAIN) ? mpcHCP65->GetProcessID() : 0;
	}
	return GetW65C816DebugRegisterValue(GetChosenMPU(), uiRegister);
}


//////////////////////////////////////////////////////////////////////////
//
// The process ID can't be changed.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::SetRegisterValue(size uiRegister, uint64 uiValue)
{
	if (uiRegister == HCP65_DEBUG_REGISTER_PROCESS)
	{
		return false;
	}
	return SetW65C816DebugRegisterValue(GetChosenMPU(), uiRegister, uiValue);
}
uint32 CHCP65DebugTarget::GetProgramAddress(void)		{ return GetChosenMPU()->GetProgramAddress(); }
uint32 CHCP65DebugTarget::GetStackPointer(void) const			{ return GetChosenMPU()->GetS(); }
CBreakpoints* CHCP65DebugTarget::GetBreakpoints(void)	{ return mpcHCP65->GetModeBreakpoints(true); }
size CHCP65DebugTarget::NumBreakpointSpaces(void) const		{ return 2 + NumCoprocessors(); }
bool CHCP65DebugTarget::IsStopped(void) const					{ return mpcHCP65->IsStopped(); }
void CHCP65DebugTarget::Reset(void)						{ mpcHCP65->Reset(); }


//////////////////////////////////////////////////////////////////////////
//
// The chosen processor's: the CPU's, or a coprocessor's.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::IsAtBreakpoint(void) const
{
	if (muiChosen == DEBUG_PROCESSOR_MAIN)
	{
		return mpcHCP65->IsAtBreakpoint();
	}
	return GetChosenMPU()->IsAtBreakpoint();
}


//////////////////////////////////////////////////////////////////////////
//
// The whole computer, for uiBudget CPU cycles, stopping at any
// processor's breakpoint.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::Run(uint64 uiBudget)
{
	ClearHits();
	mpcHCP65->Run(uiBudget);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::SetProgramAddress(uint32 uiAddress)
{
	GetChosenMPU()->TestSetProgramCounter((uint8)(uiAddress >> 16), (uint16)uiAddress);
}


//////////////////////////////////////////////////////////////////////////
//
// One instruction of the chosen processor, with the devices and the
// coprocessors kept up with it: a Run of a cycle always does exactly one
// CPU step.  An instruction that enters the kernal's copier
// (CHCP65DebugPort::IsCopier) is stepped with all of the copier's, to the
// kernel mode instruction after it.  A coprocessor's is stepped as the
// class says; one held, stopped or with its clock stopped can't be.  False
// if any processor stopped at a breakpoint or after a watched access (the
// CPU's own, in physical memory, or a coprocessor's).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::Step(void)
{
	CHCP65CoprocessorBoard*	pcBoard;
	int						iUnit;
	size					i;
	size					uiHit;

	ClearHits();
	if ((muiChosen != DEBUG_PROCESSOR_MAIN) && FindCoprocessor(muiChosen, &pcBoard, &iUnit))
	{
		if (!pcBoard->IsRunning(iUnit) || pcBoard->GetMPU(iUnit)->IsStopped())
		{
			return false;
		}
		pcBoard->SetStepping(iUnit);
		for (i = 0; i < HCP65_DEBUG_COPROCESSOR_STEPS; i++)
		{
			mpcHCP65->Run(1);
			if (pcBoard->TakeStepped() || mpcHCP65->IsStopped() || mpcHCP65->IsAtBreakpoint() || IsAtWatch() || mpcHCP65->GetMPU()->IsAtWatch() || FindHit(&uiHit))
			{
				break;
			}
		}
		pcBoard->SetStepping(-1);
	}
	else
	{
		mpcHCP65->Run(1);
		for (i = 0; (i < HCP65_DEBUG_COPIER_STEPS) && !mpcHCP65->IsKernelMode() && mpcHCP65->GetDebugPort()->IsCopier(mpcHCP65->GetProcessID()) && !mpcHCP65->IsStopped(); i++)
		{
			mpcHCP65->Run(1);
		}
	}
	return !mpcHCP65->IsStopped() && !mpcHCP65->IsAtBreakpoint() && !IsAtWatch() && !mpcHCP65->GetMPU()->IsAtWatch() && !FindHit(&uiHit);
}


//////////////////////////////////////////////////////////////////////////
//
// In the mode the processor is in.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::PeekMemory(uint32 uiAddress, void* pvDest, size uiSize)
{
	if (muiChosen != DEBUG_PROCESSOR_MAIN)
	{
		return PeekCoprocessor(muiChosen, uiAddress, pvDest, uiSize);
	}
	return Peek(uiAddress, pvDest, uiSize, mpcHCP65->IsKernelMode());
}


//////////////////////////////////////////////////////////////////////////
//
// Kernel mode's memory (space 0) or user mode's (1), the process's whose
// ID the processor board holds (GetUserProcess).
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::PeekSpaceMemory(size uiSpace, uint32 uiAddress, void* pvDest, size uiSize)
{
	if (uiSpace >= 2)
	{
		return PeekCoprocessor(uiSpace - 1, uiAddress, pvDest, uiSize);
	}
	return Peek(uiAddress, pvDest, uiSize, uiSpace == 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Device addresses read as $FF.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::Peek(uint32 uiAddress, void* pvDest, size uiSize, bool bKernel)
{
	size	i;
	uint8*	puiMemory;
	uint8*	puiDest;

	puiDest = (uint8*)pvDest;
	for (i = 0; i < uiSize; i++)
	{
		puiMemory = mpcHCP65->MemoryAt((uint32)(uiAddress + i), bKernel);
		puiDest[i] = puiMemory ? *puiMemory : 0xFF;
	}
	return uiSize;
}


//////////////////////////////////////////////////////////////////////////
//
// In the mode the processor is in.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::PokeMemory(uint32 uiAddress, void* pvSource, size uiSize)
{
	if (muiChosen != DEBUG_PROCESSOR_MAIN)
	{
		return PokeCoprocessor(muiChosen, uiAddress, pvSource, uiSize);
	}
	return Poke(uiAddress, pvSource, uiSize, mpcHCP65->IsKernelMode());
}


//////////////////////////////////////////////////////////////////////////
//
// Kernel mode's memory (space 0) or user mode's (1), as PeekSpaceMemory.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::PokeSpaceMemory(size uiSpace, uint32 uiAddress, void* pvSource, size uiSize)
{
	if (uiSpace >= 2)
	{
		return PokeCoprocessor(uiSpace - 1, uiAddress, pvSource, uiSize);
	}
	return Poke(uiAddress, pvSource, uiSize, uiSpace == 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Stops at the first device address.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::Poke(uint32 uiAddress, void* pvSource, size uiSize, bool bKernel)
{
	size	i;
	uint8*	puiMemory;
	uint8*	puiSource;

	puiSource = (uint8*)pvSource;
	for (i = 0; i < uiSize; i++)
	{
		puiMemory = mpcHCP65->MemoryAt((uint32)(uiAddress + i), bKernel);
		if (!puiMemory)
		{
			break;
		}
		*puiMemory = puiSource[i];
	}
	return i;
}


CDebugDecoder* CHCP65DebugTarget::GetDecoder(void)				{ return &mcDecoder; }
EDebugAddressFormat CHCP65DebugTarget::GetAddressFormat(void) const	{ return DAF_Bank; }


//////////////////////////////////////////////////////////////////////////
//
// Kernel mode's breakpoints, then user mode's: the kernal and a process
// both have code from bank 1.  Then each coprocessor's.
//
//////////////////////////////////////////////////////////////////////////
const char* CHCP65DebugTarget::GetBreakpointSpaceName(size uiSpace)
{
	if (uiSpace < 2)
	{
		return (uiSpace == 0) ? "Kernel" : "User";
	}
	MakeTitle(uiSpace - 1, mszSpaceName, DEBUG_SPACE_NAME_SIZE);
	return mszSpaceName;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CBreakpoints* CHCP65DebugTarget::GetSpaceBreakpoints(size uiSpace)
{
	CHCP65CoprocessorBoard*	pcBoard;
	int						iUnit;

	if (uiSpace < 2)
	{
		return mpcHCP65->GetModeBreakpoints(uiSpace == 0);
	}
	if (!FindCoprocessor(uiSpace - 1, &pcBoard, &iUnit))
	{
		return NULL;
	}
	return pcBoard->GetMPU(iUnit)->GetBreakpoints();
}


//////////////////////////////////////////////////////////////////////////
//
// Each mode's data watches (the server's, for every process: it tells a
// process's own apart when one is hit), then physical memory's.
//
//////////////////////////////////////////////////////////////////////////
CDataWatches* CHCP65DebugTarget::GetSpaceWatches(size uiSpace)
{
	CHCP65CoprocessorBoard*	pcBoard;
	int						iUnit;

	if (uiSpace == GetPhysicalSpace())
	{
		return mpcHCP65->GetPhysicalDataWatches();
	}
	if (uiSpace < 2)
	{
		return mpcHCP65->GetModeDataWatches(uiSpace == 0);
	}
	if (FindCoprocessor(uiSpace - 1, &pcBoard, &iUnit))
	{
		return pcBoard->GetMPU(iUnit)->GetWatches();
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The two modes', each coprocessor's and physical memory's.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::NumWatchSpaces(void) const
{
	return GetPhysicalSpace() + 1;
}


//////////////////////////////////////////////////////////////////////////
//
// An access to physical memory's watches (CHCP65::GetPhysicalWatchHit).
//
//////////////////////////////////////////////////////////////////////////
const SDataWatchHit* CHCP65DebugTarget::GetOtherWatchHit(size* puiSpace) const
{
	*puiSpace = GetPhysicalSpace();
	return mpcHCP65->GetPhysicalWatchHit();
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal gave a bank, or started or ended a process, or a coprocessor
// board's window moved.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::TakeWatchAliasesChanged(void)
{
	bool	bRemap;
	bool	bWindows;

	bRemap = mpcHCP65->TakeRemapChanged();
	bWindows = TakeWindowsChanged();
	return bRemap || bWindows;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a coprocessor board's window has moved since this last asked
// (the kernel gives each board its window as it starts).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::TakeWindowsChanged(void)
{
	CHCP65Device*	pcDevice;
	int				iWindow;
	int				i;
	bool			bChanged;

	bChanged = false;
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		pcDevice = mpcHCP65->GetDevice(i);
		iWindow = (pcDevice && pcDevice->AsCoprocessorBoard()) ? FindBoardWindow(i) : -1;
		if (iWindow != maiBoardWindows[i])
		{
			maiBoardWindows[i] = iWindow;
			bChanged = true;
		}
	}
	return bChanged;
}


//////////////////////////////////////////////////////////////////////////
//
// The window of the board in slot iSlot: the memory channel's socket that
// slot is in, -1 if none.
//
//////////////////////////////////////////////////////////////////////////
int CHCP65DebugTarget::FindBoardWindow(int iSlot) const
{
	CHCP65MemoryChannel*	pcChannel;
	int						iSocket;

	pcChannel = mpcHCP65->GetMemoryChannel();
	for (iSocket = 0; pcChannel && (iSocket < HCP65_MEMORY_NUM_SOCKETS); iSocket++)
	{
		if (pcChannel->GetSocketSlot(iSocket) == iSlot)
		{
			return pcChannel->GetSocketWindow(iSocket);
		}
	}
	return -1;
}


//////////////////////////////////////////////////////////////////////////
//
// Where coprocessor uiProcessor's address 0 is in physical main memory
// while the main bus has its memory: its board's window, chip A for
// coprocessors 0 and 1 and B for 2 and 3, a 1MB each
// (CHCP65CoprocessorBoard::GetMemoryChipBank).  False if the board has no
// window.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::FindCoprocessorWindow(size uiProcessor, uint32* puiBase) const
{
	CHCP65CoprocessorBoard*	pcBoard;
	int						iUnit;
	int						iSlot;
	int						iWindow;

	if (!FindCoprocessor(uiProcessor, &pcBoard, &iUnit, &iSlot))
	{
		return false;
	}
	iWindow = FindBoardWindow(iSlot);
	if (iWindow < 0)
	{
		return false;
	}
	*puiBase = (uint32)iWindow * HCP65_MEMORY_WINDOW_SIZE + (uint32)(iUnit / 2) * HCP65_MEMORY_CHIP_SIZE + (uint32)(iUnit % 2) * HCP65_COPROCESSOR_MEMORY_SIZE;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::WatchesChanged(void)
{
	CHCP65CoprocessorBoard*	pcBoard;
	int						iUnit;
	size					i;

	mpcHCP65->GetMPU()->WatchesChanged();
	for (i = 1; i < NumProcessors(); i++)
	{
		if (FindCoprocessor(i, &pcBoard, &iUnit))
		{
			pcBoard->GetMPU(iUnit)->WatchesChanged();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The chosen processor's: the CPU's, or a coprocessor's.
//
//////////////////////////////////////////////////////////////////////////
const SDataWatchHit* CHCP65DebugTarget::GetWatchHit(void) const
{
	return GetChosenMPU()->GetWatchHit();
}


//////////////////////////////////////////////////////////////////////////
//
// A process's user mode address is a physical one, by its remap page as it
// is now (the kernal, its copier or a device's DMA writing a buffer it was
// given): physical memory watches that too.  Not for every process
// (DEBUG_PROCESS_ANY): each sees different memory there.  Kernel mode's
// main memory, from $200000, is at its physical address.  A coprocessor's
// address is in its board's window (FindCoprocessorWindow), where the
// host reads and writes its memory, the 1MB it sees every 16 banks folded.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::GetWatchAlias(size uiSpace, uint32 uiProcess, uint32 uiAddress, size* puiAliasSpace, uint32* puiAlias)
{
	uint32	uiBase;

	uiAddress &= 0xFFFFFF;
	if ((uiSpace >= 2) && (uiSpace < NumBreakpointSpaces()))
	{
		if (!FindCoprocessorWindow(uiSpace - 1, &uiBase))
		{
			return false;
		}
		*puiAliasSpace = GetPhysicalSpace();
		*puiAlias = uiBase + (uiAddress % HCP65_COPROCESSOR_MEMORY_SIZE);
		return true;
	}
	if (uiSpace == 0)
	{
		if (uiAddress < 0x200000)
		{
			return false;
		}
		*puiAliasSpace = GetPhysicalSpace();
		*puiAlias = uiAddress;
		return true;
	}
	if ((uiSpace != 1) || (uiProcess >= HCP65_NUM_PROCESSES))
	{
		return false;
	}
	*puiAliasSpace = GetPhysicalSpace();
	*puiAlias = mpcHCP65->ProcessUserAddress((uint8)uiProcess, uiAddress);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// User mode's breakpoints for one process; kernel mode's are every
// process's (the kernal is the same in each).
//
//////////////////////////////////////////////////////////////////////////
CBreakpoints* CHCP65DebugTarget::GetProcessBreakpoints(size uiSpace, uint32 uiProcess)
{
	if ((uiSpace != 1) || (uiProcess >= HCP65_NUM_PROCESSES))
	{
		return NULL;
	}
	return mpcHCP65->GetProcessBreakpoints((uint8)uiProcess);
}


//////////////////////////////////////////////////////////////////////////
//
// Kernel mode is space 1 (its index plus one) and every process's; user
// mode is space 2, in the process the kernal says is running.  A chosen
// coprocessor is in its own space, in no process.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65DebugTarget::GetCurrentSpace(void) const
{
	if (muiChosen != DEBUG_PROCESSOR_MAIN)
	{
		return (uint32)muiChosen + 2;
	}
	return mpcHCP65->IsKernelMode() ? 1 : 2;
}


uint32 CHCP65DebugTarget::GetCurrentProcess(void) const
{
	if ((muiChosen != DEBUG_PROCESSOR_MAIN) || mpcHCP65->IsKernelMode())
	{
		return DEBUG_PROCESS_ANY;
	}
	return mpcHCP65->GetProcessID();
}


//////////////////////////////////////////////////////////////////////////
//
// The computer counts a program's instructions as it runs them, in the
// kernal's mode or a process's (CHCP65::ProfiledStep).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::CanProfile(void) const						{ return true; }
//////////////////////////////////////////////////////////////////////////
//
// The CPU is given the programs counted if one counts in kernel or user
// mode (so counting only a coprocessor's costs the CPU nothing), and each
// coprocessor the one counting in its space, if any.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::SetProfilers(CDebugProfilers* pcProfilers)
{
	CHCP65CoprocessorBoard*	pcBoard;
	CDebugProfiler*			pcProfiler;
	int						iUnit;
	size					i;
	bool					bMain;

	bMain = false;
	for (i = 0; pcProfilers && (i < pcProfilers->NumCounting()); i++)
	{
		pcProfiler = pcProfilers->GetCounting(i);
		bMain |= (pcProfiler->GetSpace() == DEBUG_SPACE_ANY) || (pcProfiler->GetSpace() == 1) || (pcProfiler->GetSpace() == 2);
	}
	mpcHCP65->SetProfilers(bMain ? pcProfilers : NULL);
	for (i = 1; i < NumProcessors(); i++)
	{
		if (FindCoprocessor(i, &pcBoard, &iUnit))
		{
			pcBoard->SetProfiler(iUnit, pcProfilers ? pcProfilers->Find(GetProcessorSpace(i), DEBUG_PROCESS_ANY) : NULL);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The process whose ID the processor board holds, which user mode's memory
// is (the last run: a kernal call's or interrupt's), if the kernal has
// said it is running.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65DebugTarget::GetUserProcess(void) const
{
	CHCP65DebugPort*	pcPort;
	SDebugProcess		sProcess;
	size				ui;

	pcPort = mpcHCP65->GetDebugPort();
	for (ui = 0; ui < pcPort->NumProcesses(); ui++)
	{
		if (pcPort->GetProcess(ui, &sProcess) && (sProcess.uiProcess == mpcHCP65->GetProcessID()))
		{
			return sProcess.uiProcess;
		}
	}
	return DEBUG_PROCESS_ANY;
}


//////////////////////////////////////////////////////////////////////////
//
// Every space's and every process's, and each coprocessor's.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::ClearBreakpoints(void)
{
	size	i;

	mpcHCP65->ClearBreakpoints();
	for (i = 2; i < NumBreakpointSpaces(); i++)
	{
		GetSpaceBreakpoints(i)->Clear();
	}
}


void CHCP65DebugTarget::EnableAllBreakpoints(bool bEnabled)
{
	size	i;

	mpcHCP65->EnableAllBreakpoints(bEnabled);
	for (i = 2; i < NumBreakpointSpaces(); i++)
	{
		GetSpaceBreakpoints(i)->EnableAll(bEnabled);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's processes, as it tells the debug port of them.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::HasProcesses(void) const								{ return true; }
size CHCP65DebugTarget::NumProcesses(void) const								{ return mpcHCP65->GetDebugPort()->NumProcesses(); }
bool CHCP65DebugTarget::GetProcess(size uiIndex, SDebugProcess* psDest)	{ return mpcHCP65->GetDebugPort()->GetProcess(uiIndex, psDest); }


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::WatchEvents(bool bWatch)
{
	mpcHCP65->GetDebugPort()->Watch(bWatch);
}


//////////////////////////////////////////////////////////////////////////
//
// A process that has ended loses its breakpoints: its ID may be given to
// the next.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::TakeProcessEvent(EDebugProcessEvent* peEvent, SDebugProcess* psDest)
{
	if (!mpcHCP65->GetDebugPort()->TakeEvent(peEvent, psDest))
	{
		return false;
	}
	if ((*peEvent == DPE_Ended) && (psDest->uiProcess < HCP65_NUM_PROCESSES))
	{
		mpcHCP65->ClearProcessBreakpoints((uint8)psDest->uiProcess);
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::TakeBreak(SDebugProcess* psProcess, uint32* puiAddress)
{
	return mpcHCP65->GetDebugPort()->TakeBreak(psProcess, puiAddress);
}


//////////////////////////////////////////////////////////////////////////
//
// A driver the kernal loaded as the debugger sees it: its file on the
// card, where it is in MPU RAM and how big.
//
//////////////////////////////////////////////////////////////////////////
static void HCP65DebugModule(SHCP65DebugDriver* psDriver, SDebugModule* psDest)
{
	psDest->uiAddress = psDriver->uiAddress;
	psDest->uiSize = psDriver->uiSize;
	memcpy(psDest->szName, psDriver->szName, DEBUG_MODULE_NAME_SIZE);
}


bool CHCP65DebugTarget::HasModules(void) const								{ return true; }
size CHCP65DebugTarget::NumModules(void) const								{ return mpcHCP65->GetDebugPort()->NumDrivers(); }


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::GetModule(size uiIndex, SDebugModule* psDest)
{
	CHCP65DebugPort*	pcPort;

	pcPort = mpcHCP65->GetDebugPort();
	if (uiIndex >= pcPort->NumDrivers())
	{
		return false;
	}
	HCP65DebugModule(pcPort->GetDriver(uiIndex), psDest);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The drivers dropped by a reset, then each one loaded since.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::TakeModuleEvent(EDebugModuleEvent* peEvent, SDebugModule* psDest)
{
	SHCP65DebugDriver	sDriver;
	CHCP65DebugPort*	pcPort;

	pcPort = mpcHCP65->GetDebugPort();
	if (pcPort->TakeDriversCleared())
	{
		*peEvent = DME_Cleared;
		return true;
	}
	if (!pcPort->TakeDriverEvent(&sDriver))
	{
		return false;
	}
	*peEvent = DME_Loaded;
	HCP65DebugModule(&sDriver, psDest);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The CPU, then each fitted coprocessor of each Coprocessor Board, in
// socket order.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::NumProcessors(void) const
{
	return 1 + NumCoprocessors();
}


size CHCP65DebugTarget::NumCoprocessors(void) const
{
	CHCP65Device*	pcDevice;
	size			uiCount;
	int				i;

	uiCount = 0;
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		pcDevice = mpcHCP65->GetDevice(i);
		if (pcDevice && pcDevice->AsCoprocessorBoard())
		{
			uiCount += (size)pcDevice->AsCoprocessorBoard()->NumFitted();
		}
	}
	return uiCount;
}


//////////////////////////////////////////////////////////////////////////
//
// Processor uiProcessor's board and unit (its coprocessor's index on the
// board), and the board's slot.  False for the CPU or one there isn't.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::FindCoprocessor(size uiProcessor, CHCP65CoprocessorBoard** ppcBoard, int* piUnit, int* piSlot) const
{
	CHCP65Device*			pcDevice;
	CHCP65CoprocessorBoard*	pcBoard;
	size					uiFirst;
	int						i;

	if (uiProcessor == DEBUG_PROCESSOR_MAIN)
	{
		return false;
	}
	uiFirst = 1;
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		pcDevice = mpcHCP65->GetDevice(i);
		pcBoard = pcDevice ? pcDevice->AsCoprocessorBoard() : NULL;
		if (pcBoard)
		{
			if (uiProcessor < uiFirst + (size)pcBoard->NumFitted())
			{
				*ppcBoard = pcBoard;
				*piUnit = (int)(uiProcessor - uiFirst);
				if (piSlot)
				{
					*piSlot = i;
				}
				return true;
			}
			uiFirst += (size)pcBoard->NumFitted();
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// "Main", "Coprocessor n" with one board, "Coprocessor b.n" with more
// (b the board's index, as the driver numbers them).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::MakeTitle(size uiProcessor, char* szDest, size uiSize) const
{
	CHCP65CoprocessorBoard*	pcBoard;
	CHCP65Device*			pcDevice;
	int						iUnit;
	int						iBoard;
	int						iBoards;
	int						i;

	if (!FindCoprocessor(uiProcessor, &pcBoard, &iUnit))
	{
		snprintf(szDest, uiSize, "%s", (uiProcessor == DEBUG_PROCESSOR_MAIN) ? "Main" : "");
		return;
	}
	iBoard = 0;
	iBoards = 0;
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		pcDevice = mpcHCP65->GetDevice(i);
		if (pcDevice && pcDevice->AsCoprocessorBoard())
		{
			if (pcDevice->AsCoprocessorBoard() == pcBoard)
			{
				iBoard = iBoards;
			}
			iBoards++;
		}
	}
	if (iBoards > 1)
	{
		snprintf(szDest, uiSize, "Coprocessor %d.%d", iBoard, iUnit);
	}
	else
	{
		snprintf(szDest, uiSize, "Coprocessor %d", iUnit);
	}
}


const char* CHCP65DebugTarget::GetProcessorTitle(size uiProcessor)
{
	MakeTitle(uiProcessor, mszTitle, DEBUG_PROCESSOR_NAME_SIZE);
	return mszTitle;
}


//////////////////////////////////////////////////////////////////////////
//
// A coprocessor's breakpoint space: its index plus one, after Kernel and
// User.  The CPU's are its modes' (DEBUG_SPACE_ANY).
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65DebugTarget::GetProcessorSpace(size uiProcessor)
{
	return (uiProcessor == DEBUG_PROCESSOR_MAIN) ? DEBUG_SPACE_ANY : (uint32)uiProcessor + 2;
}


//////////////////////////////////////////////////////////////////////////
//
// Physical memory's watch space, after every breakpoint space.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::GetPhysicalSpace(void) const
{
	return NumBreakpointSpaces();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::SelectProcessor(size uiProcessor)
{
	if (uiProcessor >= NumProcessors())
	{
		return false;
	}
	muiChosen = uiProcessor;
	return true;
}


size CHCP65DebugTarget::GetSelectedProcessor(void) const		{ return muiChosen; }


//////////////////////////////////////////////////////////////////////////
//
// After a run or a step: the CPU if it is at a breakpoint, otherwise the
// first coprocessor that stopped at one or after a watched access,
// otherwise the CPU if it or another bus master made a watched access in
// main memory (the host writing a coprocessor's memory through the
// window), otherwise the chosen processor.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::GetStoppedProcessor(void) const
{
	const SDataWatchHit*	psPhysical;
	size					uiHit;

	if (mpcHCP65->IsAtBreakpoint())
	{
		return DEBUG_PROCESSOR_MAIN;
	}
	if (FindHit(&uiHit))
	{
		return uiHit;
	}
	psPhysical = mpcHCP65->GetPhysicalWatchHit();
	if (mpcHCP65->GetMPU()->IsAtWatch() || (psPhysical && psPhysical->bHit))
	{
		return DEBUG_PROCESSOR_MAIN;
	}
	return muiChosen;
}


//////////////////////////////////////////////////////////////////////////
//
// The first coprocessor that stopped at a breakpoint, or after a watched
// access, since ClearHits.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::FindHit(size* puiProcessor) const
{
	CHCP65CoprocessorBoard*	pcBoard;
	int						iUnit;
	size					i;

	for (i = 1; i < NumProcessors(); i++)
	{
		if (FindCoprocessor(i, &pcBoard, &iUnit) && pcBoard->IsHit(iUnit))
		{
			*puiProcessor = i;
			return true;
		}
	}
	return false;
}


void CHCP65DebugTarget::ClearHits(void)
{
	CHCP65Device*	pcDevice;
	int				i;

	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		pcDevice = mpcHCP65->GetDevice(i);
		if (pcDevice && pcDevice->AsCoprocessorBoard())
		{
			pcDevice->AsCoprocessorBoard()->ClearHits();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The chosen processor's W65C816: the CPU's, or a coprocessor's.
//
//////////////////////////////////////////////////////////////////////////
CFastW65C816* CHCP65DebugTarget::GetChosenMPU(void) const
{
	CHCP65CoprocessorBoard*	pcBoard;
	int						iUnit;

	if (FindCoprocessor(muiChosen, &pcBoard, &iUnit))
	{
		return pcBoard->GetMPU(iUnit);
	}
	return mpcHCP65->GetMPU();
}


//////////////////////////////////////////////////////////////////////////
//
// A coprocessor's 1MB, as it sees it (every 16 banks again).
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::PeekCoprocessor(size uiProcessor, uint32 uiAddress, void* pvDest, size uiSize)
{
	CHCP65CoprocessorBoard*	pcBoard;
	int						iUnit;
	uint8*					puiMemory;
	size					i;

	if (!FindCoprocessor(uiProcessor, &pcBoard, &iUnit))
	{
		memset(pvDest, 0xFF, uiSize);
		return 0;
	}
	puiMemory = pcBoard->GetMemory(iUnit);
	for (i = 0; i < uiSize; i++)
	{
		((uint8*)pvDest)[i] = puiMemory[(uiAddress + (uint32)i) & (HCP65_COPROCESSOR_MEMORY_SIZE - 1)];
	}
	return uiSize;
}


size CHCP65DebugTarget::PokeCoprocessor(size uiProcessor, uint32 uiAddress, void* pvSource, size uiSize)
{
	CHCP65CoprocessorBoard*	pcBoard;
	int						iUnit;
	uint8*					puiMemory;
	size					i;

	if (!FindCoprocessor(uiProcessor, &pcBoard, &iUnit))
	{
		return 0;
	}
	puiMemory = pcBoard->GetMemory(iUnit);
	for (i = 0; i < uiSize; i++)
	{
		puiMemory[(uiAddress + (uint32)i) & (HCP65_COPROCESSOR_MEMORY_SIZE - 1)] = ((uint8*)pvSource)[i];
	}
	return uiSize;
}


//////////////////////////////////////////////////////////////////////////
//
// The processor of coprocessor uiUnit of the Coprocessor Board in slot
// uiSlot.  False if there isn't one.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::FindSlotProcessor(uint8 uiSlot, uint8 uiUnit, size* puiProcessor) const
{
	CHCP65Device*			pcDevice;
	CHCP65CoprocessorBoard*	pcBoard;
	size					uiFirst;
	int						i;

	uiFirst = 1;
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		pcDevice = mpcHCP65->GetDevice(i);
		pcBoard = pcDevice ? pcDevice->AsCoprocessorBoard() : NULL;
		if (pcBoard)
		{
			if (i == (int)uiSlot)
			{
				if ((int)uiUnit >= pcBoard->NumFitted())
				{
					return false;
				}
				*puiProcessor = uiFirst + uiUnit;
				return true;
			}
			uiFirst += (size)pcBoard->NumFitted();
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The program a coprocessor was given, as COPROC.DRV told the debug port.
// False for the CPU, or a coprocessor running none.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::GetProgram(size uiProcessor, SDebugProcessorProgram* psDest)
{
	CHCP65DebugPort*		pcPort;
	SHCP65DebugCoprocessor*	psCoprocessor;
	size					uiFound;
	size					i;

	pcPort = mpcHCP65->GetDebugPort();
	for (i = 0; i < pcPort->NumCoprocessors(); i++)
	{
		psCoprocessor = pcPort->GetCoprocessor(i);
		if (FindSlotProcessor(psCoprocessor->uiSlot, psCoprocessor->uiUnit, &uiFound) && (uiFound == uiProcessor))
		{
			memset(psDest, 0, sizeof(SDebugProcessorProgram));
			psDest->uiProcessor = (uint32)uiProcessor;
			memcpy(psDest->szName, psCoprocessor->szName, DEBUG_MODULE_NAME_SIZE);
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The next program given (or a coprocessor reset: an empty name).  One
// for a coprocessor the machine doesn't have is passed over.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::TakeProgramEvent(SDebugProcessorProgram* psDest)
{
	SHCP65DebugCoprocessor	sCoprocessor;
	size					uiProcessor;

	while (mpcHCP65->GetDebugPort()->TakeCoprocessorEvent(&sCoprocessor))
	{
		if (FindSlotProcessor(sCoprocessor.uiSlot, sCoprocessor.uiUnit, &uiProcessor))
		{
			memset(psDest, 0, sizeof(SDebugProcessorProgram));
			psDest->uiProcessor = (uint32)uiProcessor;
			memcpy(psDest->szName, sCoprocessor.szName, DEBUG_MODULE_NAME_SIZE);
			return true;
		}
	}
	return false;
}

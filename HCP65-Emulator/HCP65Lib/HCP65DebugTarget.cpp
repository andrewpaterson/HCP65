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
	mpcMachine = NULL;
	mapcMPUs[0] = pcHCP65;
	muiMPUs = 1;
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
	mpcMachine = NULL;
	muiMPUs = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Mainboard Full's machine, whose first processor is the target's: its
// others are MPU1 and MPU2, which runs and steps run with the main one
// (NULL: the target's processor alone, as on the Small Mainboard).  Each
// is told its spaces and its process IDs, for counting its programs.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::SetMachine(CHCP65Machine* pcMachine)
{
	size	i;

	mpcMachine = pcMachine;
	mapcMPUs[0] = mpcHCP65;
	muiMPUs = 1;
	if (pcMachine)
	{
		for (i = 1; (i < (size)pcMachine->NumProcessors()) && (i < HCP65_MAX_PROCESSORS); i++)
		{
			mapcMPUs[i] = pcMachine->GetProcessor((int)i);
		}
		muiMPUs = i;
	}
	for (i = 0; i < muiMPUs; i++)
	{
		mapcMPUs[i]->SetDebugSpaces((uint32)(i * 2 + 1), (uint32)(i << HCP65_DEBUG_PROCESSOR_SHIFT));
	}
	muiChosen = DEBUG_PROCESSOR_MAIN;
}


size CHCP65DebugTarget::NumMPUs(void) const						{ return muiMPUs; }
CHCP65* CHCP65DebugTarget::GetMPUComputer(size uiMPU) const		{ return (uiMPU < muiMPUs) ? mapcMPUs[uiMPU] : NULL; }


//////////////////////////////////////////////////////////////////////////
//
// The chosen MPU's computer: the main one if a coprocessor is chosen.
//
//////////////////////////////////////////////////////////////////////////
CHCP65* CHCP65DebugTarget::GetChosenComputer(void) const
{
	return (muiChosen < muiMPUs) ? mapcMPUs[muiChosen] : mpcHCP65;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether uiSpace (an index) is an MPU's: each has Kernel, then User.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::IsMPUSpace(size uiSpace, size* puiMPU, bool* pbKernel) const
{
	if (uiSpace >= muiMPUs * 2)
	{
		return false;
	}
	*puiMPU = uiSpace / 2;
	*pbKernel = (uiSpace % 2) == 0;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A process ID as the debugger has it: the MPU's number above the
// kernal's ID.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::SplitProcess(uint32 uiProcess, size* puiMPU, uint8* puiID) const
{
	if ((uiProcess == DEBUG_PROCESS_ANY) || ((uiProcess >> HCP65_DEBUG_PROCESSOR_SHIFT) >= muiMPUs) || ((uiProcess & 0xFF) >= HCP65_NUM_PROCESSES))
	{
		return false;
	}
	*puiMPU = uiProcess >> HCP65_DEBUG_PROCESSOR_SHIFT;
	*puiID = (uint8)uiProcess;
	return true;
}


uint32 CHCP65DebugTarget::JoinProcess(size uiMPU, uint32 uiID) const
{
	return (uiID == DEBUG_PROCESS_ANY) ? DEBUG_PROCESS_ANY : (uint32)((uiMPU << HCP65_DEBUG_PROCESSOR_SHIFT) | uiID);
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
		return (muiChosen < muiMPUs) ? mapcMPUs[muiChosen]->GetProcessID() : 0;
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
size CHCP65DebugTarget::NumBreakpointSpaces(void) const		{ return muiMPUs * 2 + NumCoprocessors(); }
bool CHCP65DebugTarget::IsStopped(void) const					{ return mpcHCP65->IsStopped(); }


//////////////////////////////////////////////////////////////////////////
//
// The whole machine, on Mainboard Full.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::Reset(void)
{
	if (mpcMachine)
	{
		mpcMachine->Reset();
	}
	else
	{
		mpcHCP65->Reset();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The chosen processor's: an MPU's, or a coprocessor's.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::IsAtBreakpoint(void) const
{
	if (muiChosen < muiMPUs)
	{
		return mapcMPUs[muiChosen]->IsAtBreakpoint();
	}
	return GetChosenMPU()->IsAtBreakpoint();
}


//////////////////////////////////////////////////////////////////////////
//
// The first MPU at a breakpoint, MPU0 first.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::IsAnyMPUAtBreakpoint(size* puiMPU) const
{
	size	i;

	for (i = 0; i < muiMPUs; i++)
	{
		if (mapcMPUs[i]->IsAtBreakpoint())
		{
			*puiMPU = i;
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The whole computer, for uiBudget CPU cycles, stopping at any
// processor's breakpoint: on Mainboard Full, the machine's every MPU.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::Run(uint64 uiBudget)
{
	ClearHits();
	if (mpcMachine)
	{
		mpcMachine->Run(uiBudget);
	}
	else
	{
		mpcHCP65->Run(uiBudget);
	}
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
// class says; one held, stopped or with its clock stopped can't be.  On
// Mainboard Full the whole machine runs, and an MPU's step is StepMPU's.
// False if any processor stopped at a breakpoint or after a watched
// access (an MPU's own, in physical memory, or a coprocessor's).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::Step(void)
{
	CHCP65CoprocessorBoard*	pcBoard;
	int						iUnit;
	size					i;
	size					uiHit;
	bool					bStopped;

	ClearHits();
	if ((muiChosen >= muiMPUs) && FindCoprocessor(muiChosen, &pcBoard, &iUnit))
	{
		if (!pcBoard->IsRunning(iUnit) || pcBoard->GetMPU(iUnit)->IsStopped())
		{
			return false;
		}
		pcBoard->SetStepping(iUnit);
		for (i = 0; i < HCP65_DEBUG_COPROCESSOR_STEPS; i++)
		{
			if (mpcMachine)
			{
				mpcMachine->Run(1);
			}
			else
			{
				mpcHCP65->Run(1);
			}
			if (pcBoard->TakeStepped() || mpcHCP65->IsStopped() || IsAnyMPUAtBreakpoint(&uiHit) || IsAtWatch() || mpcHCP65->GetMPU()->IsAtWatch() || FindHit(&uiHit))
			{
				break;
			}
		}
		pcBoard->SetStepping(-1);
	}
	else if (!StepMPU((muiChosen < muiMPUs) ? muiChosen : DEBUG_PROCESSOR_MAIN))
	{
		return false;
	}
	bStopped = mpcHCP65->IsStopped() || IsAnyMPUAtBreakpoint(&uiHit) || IsAtWatch() || FindHit(&uiHit);
	for (i = 0; i < muiMPUs; i++)
	{
		bStopped |= mapcMPUs[i]->GetMPU()->IsAtWatch();
	}
	return !bStopped;
}


//////////////////////////////////////////////////////////////////////////
//
// An instruction of MPU uiMPU, and the copier's with it (Step).  On
// Mainboard Full the machine runs a cycle at a time until that MPU has run
// one, so the others keep in step; one held in reset can't be stepped.
// Another MPU stopping (at its breakpoint) ends the step.  False if it
// couldn't be stepped.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::StepMPU(size uiMPU)
{
	CHCP65*		pcHCP65;
	uint64		uiCycles;
	size		i;
	size		j;
	int			iStopped;

	pcHCP65 = mapcMPUs[uiMPU];
	if (!mpcMachine)
	{
		pcHCP65->Run(1);
		for (i = 0; (i < HCP65_DEBUG_COPIER_STEPS) && !pcHCP65->IsKernelMode() && pcHCP65->GetDebugPort()->IsCopier(pcHCP65->GetProcessID()) && !pcHCP65->IsStopped(); i++)
		{
			pcHCP65->Run(1);
		}
		return true;
	}
	if (pcHCP65->IsHeldInReset() || pcHCP65->IsStopped())
	{
		return false;
	}
	for (j = 0; j < HCP65_DEBUG_COPIER_STEPS; j++)
	{
		uiCycles = pcHCP65->GetMPU()->NumCycles();
		for (i = 0; i < HCP65_DEBUG_MACHINE_STEPS; i++)
		{
			mpcMachine->Run(1);
			if ((pcHCP65->GetMPU()->NumCycles() != uiCycles) && !pcHCP65->GetMPU()->IsWaiting())
			{
				break;
			}
			iStopped = mpcMachine->GetStoppedProcessor();
			if (pcHCP65->IsStopped() || ((iStopped >= 0) && ((size)iStopped != uiMPU)))
			{
				return true;
			}
		}
		if (pcHCP65->IsKernelMode() || !pcHCP65->GetDebugPort()->IsCopier(pcHCP65->GetProcessID()) || pcHCP65->IsStopped())
		{
			break;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// In the mode the processor is in.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::PeekMemory(uint32 uiAddress, void* pvDest, size uiSize)
{
	if (muiChosen >= muiMPUs)
	{
		return PeekCoprocessor(muiChosen, uiAddress, pvDest, uiSize);
	}
	return Peek(mapcMPUs[muiChosen], uiAddress, pvDest, uiSize, mapcMPUs[muiChosen]->IsKernelMode());
}


//////////////////////////////////////////////////////////////////////////
//
// An MPU's kernel mode memory (its space 0) or user mode's (1), the
// process's whose ID its processor board holds (GetUserProcess); or a
// coprocessor's.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::PeekSpaceMemory(size uiSpace, uint32 uiAddress, void* pvDest, size uiSize)
{
	size	uiMPU;
	bool	bKernel;

	if (!IsMPUSpace(uiSpace, &uiMPU, &bKernel))
	{
		return PeekCoprocessor(uiSpace - muiMPUs, uiAddress, pvDest, uiSize);
	}
	return Peek(mapcMPUs[uiMPU], uiAddress, pvDest, uiSize, bKernel);
}


//////////////////////////////////////////////////////////////////////////
//
// Device addresses read as $FF.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::Peek(CHCP65* pcHCP65, uint32 uiAddress, void* pvDest, size uiSize, bool bKernel)
{
	size	i;
	uint8*	puiMemory;
	uint8*	puiDest;

	puiDest = (uint8*)pvDest;
	for (i = 0; i < uiSize; i++)
	{
		puiMemory = pcHCP65->MemoryAt((uint32)(uiAddress + i), bKernel);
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
	if (muiChosen >= muiMPUs)
	{
		return PokeCoprocessor(muiChosen, uiAddress, pvSource, uiSize);
	}
	return Poke(mapcMPUs[muiChosen], uiAddress, pvSource, uiSize, mapcMPUs[muiChosen]->IsKernelMode());
}


//////////////////////////////////////////////////////////////////////////
//
// Kernel mode's memory (space 0) or user mode's (1), as PeekSpaceMemory.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::PokeSpaceMemory(size uiSpace, uint32 uiAddress, void* pvSource, size uiSize)
{
	size	uiMPU;
	bool	bKernel;

	if (!IsMPUSpace(uiSpace, &uiMPU, &bKernel))
	{
		return PokeCoprocessor(uiSpace - muiMPUs, uiAddress, pvSource, uiSize);
	}
	return Poke(mapcMPUs[uiMPU], uiAddress, pvSource, uiSize, bKernel);
}


//////////////////////////////////////////////////////////////////////////
//
// Stops at the first device address.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::Poke(CHCP65* pcHCP65, uint32 uiAddress, void* pvSource, size uiSize, bool bKernel)
{
	size	i;
	uint8*	puiMemory;
	uint8*	puiSource;

	puiSource = (uint8*)pvSource;
	for (i = 0; i < uiSize; i++)
	{
		puiMemory = pcHCP65->MemoryAt((uint32)(uiAddress + i), bKernel);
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
// both have code from bank 1.  On Mainboard Full MPU1's and MPU2's after
// MPU0's ("MPU1 Kernel", "MPU1 User").  Then each coprocessor's.
//
//////////////////////////////////////////////////////////////////////////
const char* CHCP65DebugTarget::GetBreakpointSpaceName(size uiSpace)
{
	size	uiMPU;
	bool	bKernel;

	if (IsMPUSpace(uiSpace, &uiMPU, &bKernel))
	{
		if (uiMPU == 0)
		{
			return bKernel ? "Kernel" : "User";
		}
		snprintf(mszSpaceName, DEBUG_SPACE_NAME_SIZE, "MPU%d %s", (int)uiMPU, bKernel ? "Kernel" : "User");
		return mszSpaceName;
	}
	MakeTitle(uiSpace - muiMPUs, mszSpaceName, DEBUG_SPACE_NAME_SIZE);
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
	size					uiMPU;
	bool					bKernel;

	if (IsMPUSpace(uiSpace, &uiMPU, &bKernel))
	{
		return mapcMPUs[uiMPU]->GetModeBreakpoints(bKernel);
	}
	if (!FindCoprocessor(uiSpace - muiMPUs, &pcBoard, &iUnit))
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
	size					uiMPU;
	bool					bKernel;

	if (uiSpace == GetPhysicalSpace())
	{
		return mpcHCP65->GetPhysicalDataWatches();
	}
	if (IsMPUSpace(uiSpace, &uiMPU, &bKernel))
	{
		return mapcMPUs[uiMPU]->GetModeDataWatches(bKernel);
	}
	if (FindCoprocessor(uiSpace - muiMPUs, &pcBoard, &iUnit))
	{
		return pcBoard->GetMPU(iUnit)->GetWatches();
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Each MPU's two modes', each coprocessor's and physical memory's.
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
	size	i;
	bool	bRemap;
	bool	bWindows;

	bRemap = false;
	for (i = 0; i < muiMPUs; i++)
	{
		bRemap |= mapcMPUs[i]->TakeRemapChanged();
	}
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

	for (i = 0; i < muiMPUs; i++)
	{
		mapcMPUs[i]->GetMPU()->WatchesChanged();
	}
	for (i = muiMPUs; i < NumProcessors(); i++)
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
// Each MPU's alike: a process's by its own MPU's remap table.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::GetWatchAlias(size uiSpace, uint32 uiProcess, uint32 uiAddress, size* puiAliasSpace, uint32* puiAlias)
{
	uint32	uiBase;
	size	uiMPU;
	size	uiProcessMPU;
	uint8	uiID;
	bool	bKernel;

	uiAddress &= 0xFFFFFF;
	if (!IsMPUSpace(uiSpace, &uiMPU, &bKernel) && (uiSpace < NumBreakpointSpaces()))
	{
		if (!FindCoprocessorWindow(uiSpace - muiMPUs, &uiBase))
		{
			return false;
		}
		*puiAliasSpace = GetPhysicalSpace();
		*puiAlias = uiBase + (uiAddress % HCP65_COPROCESSOR_MEMORY_SIZE);
		return true;
	}
	if (uiSpace >= NumBreakpointSpaces())
	{
		return false;
	}
	if (bKernel)
	{
		if (uiAddress < 0x200000)
		{
			return false;
		}
		*puiAliasSpace = GetPhysicalSpace();
		*puiAlias = uiAddress;
		return true;
	}
	if (!SplitProcess(uiProcess, &uiProcessMPU, &uiID) || (uiProcessMPU != uiMPU))
	{
		return false;
	}
	*puiAliasSpace = GetPhysicalSpace();
	*puiAlias = mapcMPUs[uiMPU]->ProcessUserAddress(uiID, uiAddress);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// User mode's breakpoints for one process; kernel mode's are every
// process's (the kernal is the same in each).  A process's MPU is in its
// ID, so any MPU's User space gives it its own MPU's.
//
//////////////////////////////////////////////////////////////////////////
CBreakpoints* CHCP65DebugTarget::GetProcessBreakpoints(size uiSpace, uint32 uiProcess)
{
	size	uiMPU;
	size	uiProcessMPU;
	uint8	uiID;
	bool	bKernel;

	if (!IsMPUSpace(uiSpace, &uiMPU, &bKernel) || bKernel || !SplitProcess(uiProcess, &uiProcessMPU, &uiID))
	{
		return NULL;
	}
	return mapcMPUs[uiProcessMPU]->GetProcessBreakpoints(uiID);
}


//////////////////////////////////////////////////////////////////////////
//
// Kernel mode is space 1 (its index plus one) and every process's; user
// mode is space 2, in the process the kernal says is running: the chosen
// MPU's (MPUn's 2n + 1 and 2n + 2).  A chosen coprocessor is in its own
// space, in no process.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65DebugTarget::GetCurrentSpace(void) const
{
	if (muiChosen >= muiMPUs)
	{
		return (uint32)(muiChosen + muiMPUs + 1);
	}
	return (uint32)(muiChosen * 2 + (mapcMPUs[muiChosen]->IsKernelMode() ? 1 : 2));
}


uint32 CHCP65DebugTarget::GetCurrentProcess(void) const
{
	if ((muiChosen >= muiMPUs) || mapcMPUs[muiChosen]->IsKernelMode())
	{
		return DEBUG_PROCESS_ANY;
	}
	return JoinProcess(muiChosen, mapcMPUs[muiChosen]->GetProcessID());
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal runs its programs' threads in slots (Kernal/ThreadsPlan.txt
// T2), which it tells the debug port where to find (HCP65_DEBUG_SLOTS).
// The running one is the chosen MPU's running slot (in the kernal's code
// for it too); DEBUG_THREAD_ANY before the kernal has said, or for a
// coprocessor.  Thread IDs are slot IDs, MPUn's with n above
// HCP65_DEBUG_PROCESSOR_SHIFT as its process IDs are; a program's main
// slot's is the program's.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::HasThreads(void) const						{ return true; }


uint32 CHCP65DebugTarget::GetCurrentThread(void) const
{
	const SHCP65DebugSlotTable*	psSlots;

	if (muiChosen >= muiMPUs)
	{
		return DEBUG_THREAD_ANY;
	}
	psSlots = mapcMPUs[muiChosen]->GetDebugPort()->GetSlots();
	if (psSlots == NULL)
	{
		return DEBUG_THREAD_ANY;
	}
	return JoinProcess(muiChosen, PeekKernalByte(mapcMPUs[muiChosen], psSlots->uiRunning));
}


//////////////////////////////////////////////////////////////////////////
//
// A byte, or a word low byte first, in pcHCP65's kernel mode memory.
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65DebugTarget::PeekKernalByte(CHCP65* pcHCP65, uint32 uiAddress) const
{
	uint8*	puiMemory;

	puiMemory = pcHCP65->MemoryAt(uiAddress, true);
	return puiMemory ? *puiMemory : 0xFF;
}


uint16 CHCP65DebugTarget::PeekKernalWord(CHCP65* pcHCP65, uint32 uiAddress) const
{
	return (uint16)(PeekKernalByte(pcHCP65, uiAddress) | (PeekKernalByte(pcHCP65, uiAddress + 1) << 8));
}


//////////////////////////////////////////////////////////////////////////
//
// The uiIndex'th slot (counting from 0) that is a thread of uiProcess, or
// of any running process for DEBUG_PROCESS_ANY: its MPU and its entry in
// that MPU's table.  A slot is a thread while it isn't free and its program
// is running, so the kernal's own contexts aren't.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::FindThread(uint32 uiProcess, size uiIndex, size* puiMPU, uint8* puiEntry) const
{
	const SHCP65DebugSlotTable*	psSlots;
	CHCP65DebugPort*			pcPort;
	size						uiMPU;
	uint32						uiEntry;
	uint8						uiProgram;
	uint8						i;

	for (uiMPU = 0; uiMPU < muiMPUs; uiMPU++)
	{
		pcPort = mapcMPUs[uiMPU]->GetDebugPort();
		psSlots = pcPort->GetSlots();
		if (psSlots == NULL)
		{
			continue;
		}
		for (i = 0; i < psSlots->uiEntries; i++)
		{
			if (i == psSlots->sLayout.uiKernalIndex)
			{
				continue;
			}
			uiEntry = psSlots->uiTable + (uint32)i * psSlots->uiEntrySize;
			if (PeekKernalByte(mapcMPUs[uiMPU], uiEntry + psSlots->sLayout.uiStateOffset) == psSlots->sLayout.uiFree)
			{
				continue;
			}
			uiProgram = PeekKernalByte(mapcMPUs[uiMPU], uiEntry + psSlots->sLayout.uiProgramOffset);
			if (!pcPort->IsProcessRunning(uiProgram) || ((uiProcess != DEBUG_PROCESS_ANY) && (JoinProcess(uiMPU, uiProgram) != uiProcess)))
			{
				continue;
			}
			if (uiIndex == 0)
			{
				*puiMPU = uiMPU;
				*puiEntry = i;
				return true;
			}
			uiIndex--;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// How many threads uiProcess has (every running process's for
// DEBUG_PROCESS_ANY).
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::NumThreads(uint32 uiProcess)
{
	size	uiCount;
	size	uiMPU;
	uint8	uiEntry;

	for (uiCount = 0; FindThread(uiProcess, uiCount, &uiMPU, &uiEntry); uiCount++)
	{
	}
	return uiCount;
}


//////////////////////////////////////////////////////////////////////////
//
// The uiIndex'th thread of uiProcess.  The running one's registers are its
// MPU's; another's are those its program had when it last entered the
// kernal (GetSavedThreadRegisters).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::GetThread(uint32 uiProcess, size uiIndex, SDebugThread* psDest)
{
	const SHCP65DebugSlotTable*	psSlots;
	const SHCP65DebugSlots*		psLayout;
	CHCP65*						pcHCP65;
	size						uiMPU;
	size						uiChosen;
	size						i;
	uint32						uiEntry;
	uint16						uiRoomBottom;
	uint16						uiRoomSize;
	uint8						uiIndexInTable;
	uint8						uiState;
	uint8						uiProgram;
	uint8						uiSlot;

	if (!FindThread(uiProcess, uiIndex, &uiMPU, &uiIndexInTable))
	{
		return false;
	}
	pcHCP65 = mapcMPUs[uiMPU];
	psSlots = pcHCP65->GetDebugPort()->GetSlots();
	psLayout = &psSlots->sLayout;
	uiEntry = psSlots->uiTable + (uint32)uiIndexInTable * psSlots->uiEntrySize;
	uiSlot = (uint8)(psLayout->uiBaseID + uiIndexInTable);
	uiState = PeekKernalByte(pcHCP65, uiEntry + psLayout->uiStateOffset);
	uiProgram = PeekKernalByte(pcHCP65, uiEntry + psLayout->uiProgramOffset);
	uiRoomBottom = PeekKernalWord(pcHCP65, uiEntry + psLayout->uiRoomBottomOffset);
	uiRoomSize = PeekKernalWord(pcHCP65, uiEntry + psLayout->uiRoomSizeOffset);

	memset(psDest, 0, sizeof(SDebugThread));
	psDest->uiThread = JoinProcess(uiMPU, uiSlot);
	psDest->uiProcess = JoinProcess(uiMPU, uiProgram);
	if (PeekKernalByte(pcHCP65, psSlots->uiRunning) == uiSlot)
	{
		psDest->uiState = DTS_Running;
	}
	else if (uiState == psLayout->uiRunnable)
	{
		psDest->uiState = DTS_Ready;
	}
	else if (uiState == psLayout->uiSleeping)
	{
		psDest->uiState = DTS_Waiting;
	}
	else
	{
		psDest->uiState = DTS_Ended;
	}
	if (uiRoomSize != 0)
	{
		psDest->uiStackLowest = uiRoomBottom;
		psDest->uiStackHighest = (uint32)uiRoomBottom + uiRoomSize - 1;
	}

	if (psDest->uiState == DTS_Running)
	{
		uiChosen = muiChosen;
		muiChosen = uiMPU;
		for (i = 0; (i < NumRegisters()) && (i < DEBUG_THREAD_REGISTERS); i++)
		{
			psDest->auiRegisters[i] = GetRegisterValue(i);
		}
		psDest->uiAddress = GetProgramAddress();
		muiChosen = uiChosen;
	}
	else
	{
		//In its program, in user mode, where the RTI back goes.
		GetSavedThreadRegisters(pcHCP65, psSlots, uiEntry, uiProgram, psDest->auiRegisters);
		psDest->uiAddress = (uint32)((psDest->auiRegisters[DW65C816R_PBR] << 16) | psDest->auiRegisters[DW65C816R_PC]);
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The registers of a thread that isn't running, as it will have them when
// the kernal returns to it: those its program had when it entered the
// kernal (the slot's call state: A, X, Y, S, D and the data bank), and the
// interrupt's frame above that S in the program's bank 0 (P, PC and the
// program bank), which the RTI back pulls.  It is native, in its program.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::GetSavedThreadRegisters(CHCP65* pcHCP65, const SHCP65DebugSlotTable* psSlots, uint32 uiEntry, uint8 uiProgram, uint64* puiDest) const
{
	uint32	uiCall;
	uint16	uiS;
	uint8	auiFrame[4];
	uint8*	puiMemory;
	size	i;

	uiCall = uiEntry + psSlots->sLayout.uiCallOffset;
	uiS = PeekKernalWord(pcHCP65, uiCall + 6);
	for (i = 0; i < 4; i++)
	{
		puiMemory = pcHCP65->MainMemoryAt(pcHCP65->ProcessUserAddress(uiProgram, (uint16)(uiS + 1 + i)));
		auiFrame[i] = puiMemory ? *puiMemory : 0xFF;
	}
	puiDest[DW65C816R_C] = PeekKernalWord(pcHCP65, uiCall + 0);
	puiDest[DW65C816R_X] = PeekKernalWord(pcHCP65, uiCall + 2);
	puiDest[DW65C816R_Y] = PeekKernalWord(pcHCP65, uiCall + 4);
	puiDest[DW65C816R_S] = (uint16)(uiS + 4);
	puiDest[DW65C816R_D] = PeekKernalWord(pcHCP65, uiCall + 8);
	puiDest[DW65C816R_DBR] = PeekKernalWord(pcHCP65, uiCall + 10) & 0xFF;
	puiDest[DW65C816R_P] = auiFrame[0];
	puiDest[DW65C816R_PC] = auiFrame[1] | (auiFrame[2] << 8);
	puiDest[DW65C816R_PBR] = auiFrame[3];
	puiDest[DW65C816R_E] = 0;
	puiDest[HCP65_DEBUG_REGISTER_PROCESS] = uiProgram;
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
// Each MPU is given the programs counted if one counts in its kernel or
// user mode (so counting only a coprocessor's costs it nothing), and each
// coprocessor the one counting in its space, if any.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::SetProfilers(CDebugProfilers* pcProfilers)
{
	CHCP65CoprocessorBoard*	pcBoard;
	CDebugProfiler*			pcProfiler;
	int						iUnit;
	size					i;
	size					j;
	uint32					uiSpace;
	bool					bMPU;

	for (j = 0; j < muiMPUs; j++)
	{
		bMPU = false;
		for (i = 0; pcProfilers && (i < pcProfilers->NumCounting()); i++)
		{
			pcProfiler = pcProfilers->GetCounting(i);
			uiSpace = pcProfiler->GetSpace();
			bMPU |= (uiSpace == DEBUG_SPACE_ANY) || (uiSpace == j * 2 + 1) || (uiSpace == j * 2 + 2);
		}
		mapcMPUs[j]->SetProfilers(bMPU ? pcProfilers : NULL);
	}
	for (i = muiMPUs; i < NumProcessors(); i++)
	{
		if (FindCoprocessor(i, &pcBoard, &iUnit))
		{
			pcBoard->SetProfiler(iUnit, pcProfilers ? pcProfilers->Find(GetProcessorSpace(i), DEBUG_PROCESS_ANY) : NULL);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The process whose ID the chosen MPU's processor board holds, which user
// mode's memory is (the last run: a kernal call's or interrupt's), if its
// kernal has said it is running.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65DebugTarget::GetUserProcess(void) const
{
	CHCP65*				pcHCP65;
	CHCP65DebugPort*	pcPort;
	SDebugProcess		sProcess;
	size				ui;

	if (muiChosen >= muiMPUs)
	{
		return DEBUG_PROCESS_ANY;
	}
	pcHCP65 = mapcMPUs[muiChosen];
	pcPort = pcHCP65->GetDebugPort();
	for (ui = 0; ui < pcPort->NumProcesses(); ui++)
	{
		if (pcPort->GetProcess(ui, &sProcess) && (sProcess.uiProcess == pcHCP65->GetProcessID()))
		{
			return JoinProcess(muiChosen, sProcess.uiProcess);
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

	for (i = 0; i < muiMPUs; i++)
	{
		mapcMPUs[i]->ClearBreakpoints();
	}
	for (i = muiMPUs * 2; i < NumBreakpointSpaces(); i++)
	{
		GetSpaceBreakpoints(i)->Clear();
	}
}


void CHCP65DebugTarget::EnableAllBreakpoints(bool bEnabled)
{
	size	i;

	for (i = 0; i < muiMPUs; i++)
	{
		mapcMPUs[i]->EnableAllBreakpoints(bEnabled);
	}
	for (i = muiMPUs * 2; i < NumBreakpointSpaces(); i++)
	{
		GetSpaceBreakpoints(i)->EnableAll(bEnabled);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's processes, as it tells the debug port of them: each MPU's,
// MPU0's first, their IDs with the MPU above (JoinProcess).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::HasProcesses(void) const								{ return true; }


size CHCP65DebugTarget::NumProcesses(void) const
{
	size	uiCount;
	size	i;

	uiCount = 0;
	for (i = 0; i < muiMPUs; i++)
	{
		uiCount += mapcMPUs[i]->GetDebugPort()->NumProcesses();
	}
	return uiCount;
}


bool CHCP65DebugTarget::GetProcess(size uiIndex, SDebugProcess* psDest)
{
	CHCP65DebugPort*	pcPort;
	size				i;

	for (i = 0; i < muiMPUs; i++)
	{
		pcPort = mapcMPUs[i]->GetDebugPort();
		if (uiIndex < pcPort->NumProcesses())
		{
			if (!pcPort->GetProcess(uiIndex, psDest))
			{
				return false;
			}
			psDest->uiProcess = JoinProcess(i, psDest->uiProcess);
			return true;
		}
		uiIndex -= pcPort->NumProcesses();
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Every MPU's debug port.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65DebugTarget::WatchEvents(bool bWatch)
{
	size	i;

	for (i = 0; i < muiMPUs; i++)
	{
		mapcMPUs[i]->GetDebugPort()->Watch(bWatch);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A process that has ended loses its breakpoints: its ID may be given to
// the next.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::TakeProcessEvent(EDebugProcessEvent* peEvent, SDebugProcess* psDest)
{
	size	i;

	for (i = 0; i < muiMPUs; i++)
	{
		if (mapcMPUs[i]->GetDebugPort()->TakeEvent(peEvent, psDest))
		{
			if ((*peEvent == DPE_Ended) && (psDest->uiProcess < HCP65_NUM_PROCESSES))
			{
				mapcMPUs[i]->ClearProcessBreakpoints((uint8)psDest->uiProcess);
			}
			psDest->uiProcess = JoinProcess(i, psDest->uiProcess);
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// A process's break call, on any MPU.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::TakeBreak(SDebugProcess* psProcess, uint32* puiAddress)
{
	size	i;

	for (i = 0; i < muiMPUs; i++)
	{
		if (mapcMPUs[i]->GetDebugPort()->TakeBreak(psProcess, puiAddress))
		{
			psProcess->uiProcess = JoinProcess(i, psProcess->uiProcess);
			return true;
		}
	}
	return false;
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
size CHCP65DebugTarget::NumModules(void) const								{ return mpcHCP65->GetDebugPort()->NumDrivers() + (mpcHCP65->GetDebugPort()->GetSeldom() ? 1 : 0); }


//////////////////////////////////////////////////////////////////////////
//
// The kernal's seldom code first (if it put it; it does before any
// driver), then the drivers.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::GetModule(size uiIndex, SDebugModule* psDest)
{
	CHCP65DebugPort*	pcPort;

	pcPort = mpcHCP65->GetDebugPort();
	if (pcPort->GetSeldom())
	{
		if (uiIndex == 0)
		{
			HCP65DebugModule(pcPort->GetSeldom(), psDest);
			return true;
		}
		uiIndex--;
	}
	if (uiIndex >= pcPort->NumDrivers())
	{
		return false;
	}
	HCP65DebugModule(pcPort->GetDriver(uiIndex), psDest);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The drivers and seldom code dropped by a reset, then the seldom code
// put since, then each driver loaded since.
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
	if (!pcPort->TakeSeldomEvent(&sDriver) && !pcPort->TakeDriverEvent(&sDriver))
	{
		return false;
	}
	*peEvent = DME_Loaded;
	HCP65DebugModule(&sDriver, psDest);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The MPUs (one on the Small Mainboard), then each fitted coprocessor of
// each of the main processor's Coprocessor Boards, in socket order.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::NumProcessors(void) const
{
	return muiMPUs + NumCoprocessors();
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
// board), and the board's slot.  False for an MPU or one there isn't.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65DebugTarget::FindCoprocessor(size uiProcessor, CHCP65CoprocessorBoard** ppcBoard, int* piUnit, int* piSlot) const
{
	CHCP65Device*			pcDevice;
	CHCP65CoprocessorBoard*	pcBoard;
	size					uiFirst;
	int						i;

	if (uiProcessor < muiMPUs)
	{
		return false;
	}
	uiFirst = muiMPUs;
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
// "Main" (on Mainboard Full "MPU0", "MPU1" and "MPU2"), "Coprocessor n"
// with one board, "Coprocessor b.n" with more (b the board's index, as
// the driver numbers them).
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

	if (uiProcessor < muiMPUs)
	{
		if (mpcMachine)
		{
			snprintf(szDest, uiSize, "MPU%d", (int)uiProcessor);
		}
		else
		{
			snprintf(szDest, uiSize, "Main");
		}
		return;
	}
	if (!FindCoprocessor(uiProcessor, &pcBoard, &iUnit))
	{
		snprintf(szDest, uiSize, "%s", "");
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
// A coprocessor's breakpoint space: its index plus one, after the MPUs'
// Kernel and User.  An MPU's are its modes' (DEBUG_SPACE_ANY): a
// breakpoint in every space is in each MPU's Kernel and User spaces (the
// kernal is the same on each), never a coprocessor's.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65DebugTarget::GetProcessorSpace(size uiProcessor)
{
	if (uiProcessor < muiMPUs)
	{
		return DEBUG_SPACE_ANY;
	}
	return (uint32)(uiProcessor + muiMPUs + 1);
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
// After a run or a step: the first MPU at a breakpoint (MPU0 first),
// otherwise the first coprocessor that stopped at one or after a watched
// access, otherwise the main processor if it or another bus master made a
// watched access in main memory (the host writing a coprocessor's memory
// through the window), otherwise an MPU that made a watched access,
// otherwise the chosen processor.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65DebugTarget::GetStoppedProcessor(void) const
{
	const SDataWatchHit*	psPhysical;
	size					uiHit;
	size					i;

	if (IsAnyMPUAtBreakpoint(&uiHit))
	{
		return uiHit;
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
	for (i = 1; i < muiMPUs; i++)
	{
		if (mapcMPUs[i]->GetMPU()->IsAtWatch())
		{
			return i;
		}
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

	for (i = muiMPUs; i < NumProcessors(); i++)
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
// The chosen processor's W65C816: an MPU's, or a coprocessor's.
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
	return GetChosenComputer()->GetMPU();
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

	uiFirst = muiMPUs;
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

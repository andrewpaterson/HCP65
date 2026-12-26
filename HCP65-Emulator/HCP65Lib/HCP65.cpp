#include <stdlib.h>
#include <string.h>
#include "BaseLib/ConstructorCall.h"
#include "BaseLib/PointerFunctions.h"
#include "HCP65.h"
#include "EmulatorDebugLib/FlatW65C816DebugTarget.h"


//////////////////////////////////////////////////////////////////////////
//
// uiClockRate is the CPU's clock in Hz; it turns cycles into time for the
// crystal driven timer and devices.  Erased flash reads $FF.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::Init(uint64 uiClockRate)
{
	int		i;

	muiClockRate = uiClockRate;
	mpuiRAM = (uint8*)malloc(HCP65_MPU_RAM_SIZE);
	mpuiROM = (uint8*)malloc(HCP65_MPU_ROM_SIZE);
	memset(mpuiRAM, 0, HCP65_MPU_RAM_SIZE);
	memset(mpuiROM, 0xFF, HCP65_MPU_ROM_SIZE);
	mcOwnMain.Init();
	mcOwnMain.AddProcessor(this);
	mpcMain = &mcOwnMain;

	mcMPU.Init(ReadByte, WriteByte, this, mpuiRAM, HCP65_MPU_RAM_SIZE);
	mcMPU.SetSignal(Signal);
	mcKernelBreakpoints.Init();
	mcUserBreakpoints.Init();
	memset(mapcProcessBreakpoints, 0, sizeof(mapcProcessBreakpoints));
	mcKernelDataWatches.Init();
	mcUserDataWatches.Init();
	msPhysicalHit.Clear();
	mbPhysicalHitHeld = false;
	mbRemapChanged = false;
	mbStopRun = false;
	mbRunEnded = false;
	mbHeldInReset = false;
	mbContentionSeen = false;
	mpcProfilers = NULL;
	muiDebugSpace = 1;
	muiDebugProcesses = 0;

	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		mapcDevices[i] = NULL;
	}
	mcRegisters.Init();
	mcRegisters.Attach(this);
	mapcDevices[0] = &mcRegisters;
	mcChannel.Init();
	mcChannel.Attach(this);
	mapcDevices[HCP65_MEMORY_CHANNEL_SLOT] = &mcChannel;
	mcDebugPort.Init(this);

	mbNativeLatch = false;
	mbBank0Claimed = true;
	mbKernel = true;
	muiInterruptDepth = 0;
	muiProcessID = 0;
	muiDeviceEnables = 0;
	muiInstructions = 0;
	muiInstructionsCleared = 0;
	muiChunkEnd = 0;
	UpdateMode();
}


//////////////////////////////////////////////////////////////////////////
//
// The devices in the sockets belong to the caller.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::Kill(void)
{
	int		i;

	for (i = HCP65_MEMORY_CHANNEL_SLOT + 1; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (mapcDevices[i])
		{
			mapcDevices[i]->Attach(NULL);
			mapcDevices[i] = NULL;
		}
	}
	mcDebugPort.Kill();
	mcChannel.Kill();
	mcRegisters.Kill();
	mcMPU.Kill();
	for (i = 0; i < HCP65_NUM_PROCESSES; i++)
	{
		ClearProcessBreakpoints((uint8)i);
	}
	mcUserBreakpoints.Kill();
	mcKernelBreakpoints.Kill();
	mcOwnMain.Kill();
	mcUserDataWatches.Kill();
	mcKernelDataWatches.Kill();
	SafeFree(mpuiROM);
	SafeFree(mpuiRAM);
}


//////////////////////////////////////////////////////////////////////////
//
// The processor uses the machine's main memory, pcMain (which it has been
// added to), from now on; NULL for its own.  Main memory is mapped again.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetMainMemory(CHCP65MainMemory* pcMain)
{
	mpcMain = pcMain ? pcMain : &mcOwnMain;
	mpcMain->Map();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CHCP65MainMemory* CHCP65::GetMainMemory(void)
{
	return mpcMain;
}


//////////////////////////////////////////////////////////////////////////
//
// Puts pcDevice in socket iSlot (2-7 or 16-19), or empties it with NULL.
// A device that decodes A16 needs a 128KB socket.  Slot 1 is the main
// memory channel's.  Main memory is mapped again: the socket may hold a
// memory board.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::SetDevice(int iSlot, CHCP65Device* pcDevice)
{
	uint32	uiSlotSize;

	if ((iSlot > HCP65_MEMORY_CHANNEL_SLOT) && (iSlot <= 7))
	{
		uiSlotSize = HCP65_SMALL_SLOT_SIZE;
	}
	else if ((iSlot >= 16) && (iSlot <= 19))
	{
		uiSlotSize = HCP65_LARGE_SLOT_SIZE;
	}
	else
	{
		return false;
	}

	if (pcDevice && (pcDevice->GetMinimumSlotSize() > uiSlotSize))
	{
		return false;
	}

	if (mapcDevices[iSlot])
	{
		mapcDevices[iSlot]->Attach(NULL);
	}
	mapcDevices[iSlot] = pcDevice;
	if (pcDevice)
	{
		pcDevice->Attach(this);
		pcDevice->Reset();
		pcDevice->SetHeldInReset((muiDeviceEnables & (1u << iSlot)) == 0);
	}
	MapMainMemory();
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CHCP65Device* CHCP65::GetDevice(int iSlot)
{
	if ((iSlot < 0) || (iSlot >= HCP65_NUM_DEVICE_SLOTS))
	{
		return NULL;
	}
	return mapcDevices[iSlot];
}


//////////////////////////////////////////////////////////////////////////
//
// Copies a ROM image to the start of the MPU ROM.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::LoadROM(uint8* puiData, size uiSize)
{
	if (uiSize > HCP65_MPU_ROM_SIZE)
	{
		return false;
	}
	memcpy(mpuiROM, puiData, uiSize);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The system reset.  The interrupt depth is cleared and the reset vector
// pull counts it up to one.  Every device is held in reset.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::Reset(void)
{
	int		i;

	mbNativeLatch = false;
	mbBank0Claimed = true;
	muiInterruptDepth = 0;
	muiProcessID = 0;
	if (mpcMain == &mcOwnMain)
	{
		//A machine's processors share main memory: the machine resets it.
		mcOwnMain.Reset();
	}
	muiInstructionsCleared = muiInstructions;
	msPhysicalHit.Clear();
	mbPhysicalHitHeld = false;
	mbRemapChanged = true;
	if (mpcMain->IsFill())
	{
		memset(mpuiRAM, mpcMain->GetFillByte(), HCP65_MPU_RAM_SIZE);
		FillMemoryChips();
	}
	mcRegisters.Reset();
	SetDeviceEnables(0);
	for (i = 1; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (mapcDevices[i])
		{
			mapcDevices[i]->Reset();
		}
	}
	mcDebugPort.Reset();
	UpdateMode();
	mcMPU.SetIRQ(false);
	mcMPU.SetNMI(false);
	mcMPU.Reset();
}


//////////////////////////////////////////////////////////////////////////
//
// The processor's ~Reset held low, or let go: it starts from its reset
// vector when it is let go.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetHeldInReset(bool bHeld)
{
	if (bHeld == mbHeldInReset)
	{
		return;
	}
	mbHeldInReset = bHeld;
	if (!bHeld)
	{
		Reset();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// uiCycles pass with the processor running nothing (held in reset, or
// stopped by STP): its devices keep time.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::Idle(uint64 uiCycles)
{
	mcMPU.Idle(uiCycles);
	CatchUpDevices(mcMPU.NumCycles());
	UpdateInterrupts();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::IsHeldInReset(void) const
{
	return mbHeldInReset;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs for at least uiCycles cycles (it finishes the instruction that
// crosses the end) or until the processor stops or the next instruction is
// at one of its enabled breakpoints (IsAtBreakpoint), or after an access
// to a physical watch (GetPhysicalWatchHit).  The run is cut into chunks
// that end where a device's interrupt changes, so interrupts are raised on
// the instruction they should be.  Returns the cycles run; while the
// processor is held in reset they only pass (Idle).
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65::Run(uint64 uiCycles)
{
	uint64	uiStart;
	uint64	uiEnd;
	uint64	uiEvent;
	bool	bRunning;
	bool	bWaiting;
	bool	bStepped;

	mbRunEnded = false;
	if (mbHeldInReset)
	{
		Idle(uiCycles);
		return uiCycles;
	}
	uiStart = mcMPU.NumCycles();
	uiEnd = uiStart + uiCycles;
	bRunning = true;
	mbStopRun = false;
	if (!mbPhysicalHitHeld)
	{
		msPhysicalHit.Clear();
	}
	while (bRunning && !mbStopRun && (mcMPU.NumCycles() < uiEnd))
	{
		muiChunkEnd = uiEnd;
		uiEvent = NextDeviceEvent();
		if (uiEvent < muiChunkEnd)
		{
			muiChunkEnd = uiEvent;
		}

		//At least one step, so that an event that is already due cannot stop the run.
		do
		{
			bWaiting = mcMPU.IsWaiting();
			bStepped = mpcProfilers ? ProfiledStep() : mcMPU.Step();
			if (!bWaiting && !mcMPU.IsAtBreakpoint())
			{
				//Not a cycle of waiting, nor a return before an instruction at a breakpoint.
				muiInstructions++;
			}
			if (!bStepped)
			{
				bRunning = false;
				break;
			}
		}
		while (!mbStopRun && (mcMPU.NumCycles() < muiChunkEnd));

		CatchUpDevices(mcMPU.NumCycles());
		UpdateInterrupts();
	}
	muiChunkEnd = 0;
	mbRunEnded = !bRunning || mbStopRun;
	return mcMPU.NumCycles() - uiStart;
}


//////////////////////////////////////////////////////////////////////////
//
// While a program is counted in kernel or user mode each instruction run
// is given to the profiler (of pcProfilers, NULL when none is) that counts
// where it runs: in kernel mode, or in user mode in a process.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetProfilers(CDebugProfilers* pcProfilers)
{
	mpcProfilers = pcProfilers;
}


//////////////////////////////////////////////////////////////////////////
//
// The debugger's kernel mode space for this processor (its index plus
// one; user mode's is the next) and what its process IDs have above them:
// 1 and 0 for the main processor, Mainboard Full's MPUn's after
// (CHCP65DebugTarget).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetDebugSpaces(uint32 uiKernelSpace, uint32 uiProcesses)
{
	muiDebugSpace = uiKernelSpace;
	muiDebugProcesses = uiProcesses;
}


//////////////////////////////////////////////////////////////////////////
//
// One step, and if it runs an instruction where a profiler counts, that
// instruction described to it (StepW65C816Profiled): its opcode read from
// the memory of the mode it runs in, without touching a device.  An
// interrupt taken is a step of its own, not counted (it enters kernel
// mode); so is a cycle waiting.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::ProfiledStep(void)
{
	CDebugProfiler*		pcProfiler;
	uint8*				puiOpcode;

	if (!mcMPU.IsInstructionNext())
	{
		return mcMPU.Step();
	}
	pcProfiler = mpcProfilers->Find(mbKernel ? muiDebugSpace : muiDebugSpace + 1, mbKernel ? DEBUG_PROCESS_ANY : (muiDebugProcesses | muiProcessID));
	if (!pcProfiler)
	{
		return mcMPU.Step();
	}
	puiOpcode = MemoryAt(mcMPU.GetProgramAddress(), mbKernel);
	return StepW65C816Profiled(&mcMPU, puiOpcode ? *puiOpcode : 0xFF, pcProfiler);
}


//////////////////////////////////////////////////////////////////////////
//
// Something may have changed when a device's next event is (a register was
// written, the timer started), so Run works the chunk out again after the
// current instruction.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::EndChunk(void)
{
	muiChunkEnd = 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::IsStopped(void) const
{
	return mcMPU.IsStopped();
}


//////////////////////////////////////////////////////////////////////////
//
// The last Run returned before the instruction at one of the processor's
// breakpoints; the next Run executes it.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::IsAtBreakpoint(void) const
{
	return mcMPU.IsAtBreakpoint();
}


//////////////////////////////////////////////////////////////////////////
//
// The breakpoints of kernel mode (bKernel) or user mode.  Change them at
// any time; the MPU stops at those of the mode it is in.
//
//////////////////////////////////////////////////////////////////////////
CBreakpoints* CHCP65::GetModeBreakpoints(bool bKernel)
{
	return bKernel ? &mcKernelBreakpoints : &mcUserBreakpoints;
}


//////////////////////////////////////////////////////////////////////////
//
// The data watches of kernel mode (bKernel) or user mode.  Change them at
// any time, then call the MPU's WatchesChanged.
//
//////////////////////////////////////////////////////////////////////////
CDataWatches* CHCP65::GetModeDataWatches(bool bKernel)
{
	return bKernel ? &mcKernelDataWatches : &mcUserDataWatches;
}


//////////////////////////////////////////////////////////////////////////
//
// The data watches at main memory's physical addresses.  Change them at any
// time; they are looked at from the next access.
//
//////////////////////////////////////////////////////////////////////////
CDataWatches* CHCP65::GetPhysicalDataWatches(void)
{
	return mpcMain->GetPhysicalDataWatches();
}


//////////////////////////////////////////////////////////////////////////
//
// The access to a physical watch that ended the last Run, NULL if none (or
// if it was made in the copier and the kernal hasn't set another process
// yet).
//
//////////////////////////////////////////////////////////////////////////
const SDataWatchHit* CHCP65::GetPhysicalWatchHit(void) const
{
	return (msPhysicalHit.bHit && !mbPhysicalHitHeld) ? &msPhysicalHit : NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal gave a bank or started or ended a process (its debug port's
// messages): a process's addresses may be other physical ones now.  While
// physical watches are kept Run returns after the instruction, so they
// can be filled again (TakeRemapChanged) before the next.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::RemapChanged(void)
{
	mbRemapChanged = true;
	if (mpcMain->GetPhysicalDataWatches()->Any())
	{
		StopRun();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the remap table changed (RemapChanged) since this was last asked.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::TakeRemapChanged(void)
{
	bool	bChanged;

	bChanged = mbRemapChanged;
	mbRemapChanged = false;
	return bChanged;
}


//////////////////////////////////////////////////////////////////////////
//
// User mode's breakpoints for the process uiProcess, made the first time
// it is asked for.  Change them at any time.
//
//////////////////////////////////////////////////////////////////////////
CBreakpoints* CHCP65::GetProcessBreakpoints(uint8 uiProcess)
{
	if (mapcProcessBreakpoints[uiProcess] == NULL)
	{
		mapcProcessBreakpoints[uiProcess] = NewMalloc<CBreakpoints>();
		mapcProcessBreakpoints[uiProcess]->Init();
		UseModeBreakpoints();
	}
	return mapcProcessBreakpoints[uiProcess];
}


//////////////////////////////////////////////////////////////////////////
//
// The process's breakpoints go (it has ended: its ID may be given to
// another).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::ClearProcessBreakpoints(uint8 uiProcess)
{
	if (mapcProcessBreakpoints[uiProcess] != NULL)
	{
		mapcProcessBreakpoints[uiProcess]->Kill();
		free(mapcProcessBreakpoints[uiProcess]);
		mapcProcessBreakpoints[uiProcess] = NULL;
		UseModeBreakpoints();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Every mode's and process's breakpoints go.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::ClearBreakpoints(void)
{
	size	i;

	mcKernelBreakpoints.Clear();
	mcUserBreakpoints.Clear();
	for (i = 0; i < HCP65_NUM_PROCESSES; i++)
	{
		ClearProcessBreakpoints((uint8)i);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::EnableAllBreakpoints(bool bEnabled)
{
	size	i;

	mcKernelBreakpoints.EnableAll(bEnabled);
	mcUserBreakpoints.EnableAll(bEnabled);
	for (i = 0; i < HCP65_NUM_PROCESSES; i++)
	{
		if (mapcProcessBreakpoints[i] != NULL)
		{
			mapcProcessBreakpoints[i]->EnableAll(bEnabled);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Run returns after the current instruction (a device asks, as the debug
// port does when a process starts).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::StopRun(void)
{
	mbStopRun = true;
	EndChunk();
}


//////////////////////////////////////////////////////////////////////////
//
// Whether something ended the last Run: the processor stopping, a
// breakpoint, a watched access or StopRun.  The cycles it ran don't say:
// the instruction that ended it can be the one that crossed the end.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::IsRunEnded(void) const
{
	return mbRunEnded;
}


//////////////////////////////////////////////////////////////////////////
//
// A falling edge on break input iBreak (1 to 3), an NMI source.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetBreak(int iBreak)
{
	mcRegisters.SetBreak(iBreak);
	UpdateInterrupts();
}


//////////////////////////////////////////////////////////////////////////
//
// IRQ is low while any device's interrupt line is, or the Bad Access
// board's flag is set.  NMI is the processor board's latched sources; the
// processor sees its falling edge.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::UpdateInterrupts(void)
{
	bool	bIrq;
	int		i;

	bIrq = mcRegisters.IsBadAccess();
	for (i = 1; !bIrq && i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (mapcDevices[i] && mapcDevices[i]->IsInterrupting())
		{
			bIrq = true;
			break;
		}
	}
	mcMPU.SetIRQ(bIrq);

	//~Contention is the processor's ~NMI1 (pin B4 on both mainboards): its falling edge latches Break 1, which NMI State
	//shows and masks like any source.  It stays low until the machine's reset, so a processor's own reset or clearing
	//the break doesn't bring it back.
	if (mpcMain->IsContention())
	{
		if (!mbContentionSeen)
		{
			mcRegisters.SetBreak(1);
			mbContentionSeen = true;
		}
	}
	else
	{
		mbContentionSeen = false;
	}
	mcMPU.SetNMI(mcRegisters.IsNMILow());
}


//////////////////////////////////////////////////////////////////////////
//
// The processor's NMI line as the registers have it now (a write to NMI
// State changes it at once).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::UpdateNMI(void)
{
	mcMPU.SetNMI(mcRegisters.IsNMILow());
}


//////////////////////////////////////////////////////////////////////////
//
// A vector pull masks the NMI (Enter Interrupt, the MPU NMI board's Set
// Disable NMI).  A source the timer latched in the interrupt's cycles
// before the pull has already given the processor its edge, which it
// takes once the interrupt's sequence ends, before the handler's first
// instruction (the W65C816 latches the edge itself: datasheet 2.21), so
// the timer is brought up to the pull first.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::EnterInterrupt(void)
{
	mcRegisters.CatchUp(mcMPU.NumCycles());
	mcMPU.SetNMI(mcRegisters.IsNMILow());
	mcRegisters.SetNMIEnabled(false);
	mcMPU.SetNMI(false);
}


//////////////////////////////////////////////////////////////////////////
//
// An RTI unmasks the NMI (the MPU NMI board's Set Enable NMI): a source
// still latched makes a fresh edge, taken after the RTI.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::LeaveInterrupt(void)
{
	mcRegisters.CatchUp(mcMPU.NumCycles());
	mcRegisters.SetNMIEnabled(true);
	mcMPU.SetNMI(mcRegisters.IsNMILow());
}


//////////////////////////////////////////////////////////////////////////
//
// Fill mode: memory is filled with uiFillByte at reset (and banks given to
// processes as the kernal says, FillMainMemoryBank).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetMemoryFill(bool bFill, uint8 uiFillByte)
{
	mpcMain->SetFill(bFill, uiFillByte);
}


//////////////////////////////////////////////////////////////////////////
//
// In fill mode, the 64KB main memory bank uiBank is filled (by the host).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::FillMainMemoryBank(uint8 uiBank)
{
	mpcMain->FillBank(uiBank);
}


//////////////////////////////////////////////////////////////////////////
//
// Every memory board's chips, all of them (mapped or not).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::FillMemoryChips(void)
{
	uint8*	puiChip;
	int		i;
	int		iChip;

	for (i = HCP65_MEMORY_CHANNEL_SLOT + 1; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		for (iChip = 0; mapcDevices[i] && (iChip < 2); iChip++)
		{
			puiChip = mapcDevices[i]->GetMemoryChip(iChip);
			if (puiChip)
			{
				memset(puiChip, mpcMain->GetFillByte(), HCP65_MEMORY_CHIP_SIZE);
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A device in this processor's socket (the SD Card Board's DMA) uses main
// memory, in this processor's slot, until uiUntil.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetMainMemoryBusy(uint64 uiUntil)
{
	mpcMain->SetBusy(this, uiUntil);
}


//////////////////////////////////////////////////////////////////////////
//
// The byte at uiPhysical in main memory as a device that has the main bus
// reads it (a board's DMA): $FF where no chip answers, or once contention
// has shut main memory off.
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65::ReadMainAsMaster(uint32 uiPhysical)
{
	if (mpcMain->GetPhysicalDataWatches()->AnyReads())
	{
		WatchPhysical(uiPhysical, false);
	}
	return mpcMain->Read(uiPhysical);
}


//////////////////////////////////////////////////////////////////////////
//
// A device that has the main bus writes uiValue at uiPhysical: as the
// processor's write, a watched chip's board is given it.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::WriteMainAsMaster(uint32 uiPhysical, uint8 uiValue)
{
	if (mpcMain->GetPhysicalDataWatches()->AnyWrites())
	{
		WatchPhysical(uiPhysical, true);
	}
	mpcMain->Write(uiPhysical, uiValue);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::IsContention(void) const
{
	return mpcMain->IsContention();
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a processor access to main memory reaches it: not while a device
// in its own sockets is using it (that latches Contention; another
// processor's devices have their slots) or once Contention is latched.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::MainMemoryAccess(void)
{
	if (!mpcMain->IsContention() && mpcMain->IsBusy(this, mcMPU.NumCycles()))
	{
		mpcMain->SetContention();
		EndChunk();
	}
	return !mpcMain->IsContention();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::CatchUpDevices(uint64 uiCycle)
{
	int		i;

	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (mapcDevices[i])
		{
			mapcDevices[i]->CatchUp(uiCycle);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65::NextDeviceEvent(void)
{
	uint64	uiNext;
	uint64	uiEvent;
	int		i;

	uiNext = HCP65_NEVER;
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (mapcDevices[i])
		{
			uiEvent = mapcDevices[i]->NextEvent();
			if (uiEvent < uiNext)
			{
				uiNext = uiEvent;
			}
		}
	}
	return uiNext;
}


//////////////////////////////////////////////////////////////////////////
//
// Kernel mode is a non-zero interrupt depth, or before the processor has
// been native.  MPU RAM is the processor's flat block only when it is at
// address 0: kernel mode after the swap, but for bank 0 while the kernel
// hasn't claimed it (IsProcessBank0).  The MPU looks at the mode's
// breakpoints.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::UpdateMode(void)
{
	mbKernel = (muiInterruptDepth != 0) || !mbNativeLatch;
	UseModeBreakpoints();
	if (mbKernel && mbNativeLatch)
	{
		mcMPU.SetHole(0, mbBank0Claimed ? 0 : 0x10000);
	}
	else
	{
		mcMPU.SetHole(0, HCP65_MPU_RAM_SIZE);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The processor's bus events.  The interrupt pushes happen before the
// vector pull (so in the interrupted mode) and RTI's pulls after its opcode
// fetch (so in the mode being returned to).  The vector pull counts the
// interrupt depth up, but the processor board's mode is a latch that the
// rest of the board sees from the next cycle: the vector's first byte is
// read in the mode interrupted (from a process's own bank 0, which is why
// the kernal copies its vectors into every process's) and its second in
// kernel mode.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::Signal(void* pvContext, uint8 uiSignal)
{
	CHCP65*		pcHCP65;

	pcHCP65 = (CHCP65*)pvContext;
	if (uiSignal == FAST_W65C816_SIGNAL_VECTOR_PULL)
	{
		pcHCP65->muiInterruptDepth = (uint8)((pcHCP65->muiInterruptDepth + 1) & 0x7F);
		pcHCP65->EnterInterrupt();
	}
	else if (uiSignal == FAST_W65C816_SIGNAL_VECTOR_SECOND)
	{
		pcHCP65->UpdateMode();
	}
	else if (uiSignal == FAST_W65C816_SIGNAL_RTI)
	{
		pcHCP65->muiInterruptDepth = (uint8)((pcHCP65->muiInterruptDepth - 1) & 0x7F);
		pcHCP65->UpdateMode();
		pcHCP65->LeaveInterrupt();
	}
	else if (uiSignal == FAST_W65C816_SIGNAL_NATIVE)
	{
		if (!pcHCP65->mbNativeLatch)
		{
			pcHCP65->mbNativeLatch = true;
			pcHCP65->mcRegisters.StartTimer(pcHCP65->mcMPU.NumCycles());
			pcHCP65->UpdateMode();
			pcHCP65->EndChunk();
		}
	}
	else if (uiSignal == FAST_W65C816_SIGNAL_WDM)
	{
		pcHCP65->HearWDM();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A WDM has run.  In kernel mode with the debug signature it is the
// kernal telling the debug port something: the message is at X:A.  The
// processor doesn't read any of this, so no devices are touched: a message
// that isn't all in memory is ignored.  What the port answers in the
// message is written back to it.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::HearWDM(void)
{
	SHCP65DebugMessage	sMessage;
	uint8*				puiMessage;
	uint8*				puiByte;
	uint32				uiAddress;
	size				i;

	if (!mbKernel)
	{
		return;
	}
	puiByte = MemoryAt(((uint32)mcMPU.GetProgramBank() << 16) | (uint16)(mcMPU.GetProgramCounter() - 1));
	if ((puiByte == NULL) || (*puiByte != HCP65_DEBUG_WDM_SIGNATURE))
	{
		return;
	}

	uiAddress = ((uint32)(mcMPU.GetX() & 0xFF) << 16) | mcMPU.GetC();
	puiMessage = (uint8*)&sMessage;
	for (i = 0; i < sizeof(SHCP65DebugMessage); i++)
	{
		puiByte = MemoryAt((uint32)(uiAddress + i));
		if (puiByte == NULL)
		{
			return;
		}
		puiMessage[i] = *puiByte;
	}
	mcDebugPort.Tell(&sMessage);
	for (i = 0; i < sizeof(SHCP65DebugMessage); i++)
	{
		puiByte = MemoryAt((uint32)(uiAddress + i));
		if (*puiByte != puiMessage[i])
		{
			*puiByte = puiMessage[i];
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A user mode address's physical main memory address, for the running
// process.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65::UserAddress(uint32 uiAddress)
{
	return ProcessUserAddress(muiProcessID, uiAddress);
}


//////////////////////////////////////////////////////////////////////////
//
// The physical main memory address the process uiProcess sees at
// uiAddress in user mode (by its page of the remap table as it is now),
// which kernel mode sees at the same address.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65::ProcessUserAddress(uint8 uiProcess, uint32 uiAddress)
{
	uint8	uiBank;

	uiBank = mpuiRAM[HCP65_REMAP_TABLE + ((uint32)uiProcess << 8) + ((uiAddress >> 16) & 0xFF)];
	return ((uint32)uiBank << 16) | (uiAddress & 0xFFFF);
}


//////////////////////////////////////////////////////////////////////////
//
// uiPhysical, where a write through the remap table goes.  Physical bank 0
// is a bank the process hasn't: the write goes there all the same, and the
// Bad Access board, if it is fitted, latches it and pulls IRQ low.  A read
// isn't looked at: the compiler reads a byte with the one after it, which
// can be in a bank the process hasn't.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65::CheckUserWrite(uint32 uiPhysical)
{
	if ((uiPhysical < 0x10000) && mcRegisters.SetBadAccess())
	{
		mcMPU.SetIRQ(true);
		EndChunk();
	}
	return uiPhysical;
}


//////////////////////////////////////////////////////////////////////////
//
// The device at a kernel mode address from $100000 to $1FFFFF, or NULL.
//
//////////////////////////////////////////////////////////////////////////
CHCP65Device* CHCP65::DecodeDevice(uint32 uiAddress, uint32* puiOffset)
{
	if (uiAddress < 0x140000)
	{
		*puiOffset = uiAddress & (HCP65_SMALL_SLOT_SIZE - 1);
		return mapcDevices[(uiAddress >> 15) & 7];
	}
	else if (uiAddress >= 0x180000)
	{
		*puiOffset = uiAddress & (HCP65_LARGE_SLOT_SIZE - 1);
		return mapcDevices[16 + ((uiAddress >> 17) & 3)];
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The processor reading main memory at the physical address uiPhysical:
// $FF where no chip answers or main memory is shut off (contention).
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65::ReadMain(uint32 uiPhysical)
{
	if (mpcMain->GetPhysicalDataWatches()->AnyReads() && (mbKernel || mcDebugPort.IsCopier(muiProcessID)))
	{
		WatchPhysical(uiPhysical, false);
	}
	MainMemoryAccess();
	return mpcMain->Read(uiPhysical);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::WriteMain(uint32 uiPhysical, uint8 uiValue)
{
	if (mpcMain->GetPhysicalDataWatches()->AnyWrites())
	{
		WatchPhysical(uiPhysical, true);
	}
	MainMemoryAccess();
	mpcMain->Write(uiPhysical, uiValue);
}


//////////////////////////////////////////////////////////////////////////
//
// An access to main memory at uiPhysical, while a physical watch of its
// kind is enabled: the first watched one since Run began is the hit, and
// ends the run after the instruction, unless the copier made it: then it is
// held until the kernal sets another process (SetProcessID).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::WatchPhysical(uint32 uiPhysical, bool bWrite)
{
	if (msPhysicalHit.bHit)
	{
		return;
	}
	mpcMain->GetPhysicalDataWatches()->Access(uiPhysical & 0xFFFFFF, 1, bWrite, &msPhysicalHit);
	if (msPhysicalHit.bHit)
	{
		mbPhysicalHitHeld = mcDebugPort.IsCopier(muiProcessID);
		if (!mbPhysicalHitHeld)
		{
			StopRun();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A bus read, as the processor would make it now.  Nothing drives the
// data bus for an empty socket.
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65::Read(uint32 uiAddress)
{
	CHCP65Device*	pcDevice;
	uint32			uiOffset;
	uint8			uiValue;

	uiAddress &= 0xFFFFFF;
	if (!mbKernel || IsProcessBank0(uiAddress, mcMPU.IsFetching()))
	{
		return ReadMain(UserAddress(uiAddress));
	}

	if (uiAddress >= 0x200000)
	{
		return ReadMain(uiAddress);
	}

	if (uiAddress < 0x100000)
	{
		//ROM is the upper half once native, the lower half before.
		if ((uiAddress >= HCP65_MPU_RAM_SIZE) == mbNativeLatch)
		{
			return mpuiROM[uiAddress & (HCP65_MPU_ROM_SIZE - 1)];
		}
		return mpuiRAM[uiAddress & (HCP65_MPU_RAM_SIZE - 1)];
	}

	pcDevice = DecodeDevice(uiAddress, &uiOffset);
	if (!pcDevice)
	{
		return 0xFF;
	}
	if (pcDevice == &mcRegisters)
	{
		//The interrupt registers read every device.
		CatchUpDevices(mcMPU.NumCycles());
	}
	else
	{
		pcDevice->CatchUp(mcMPU.NumCycles());
	}
	uiValue = pcDevice->Read(uiOffset);
	UpdateInterrupts();
	EndChunk();
	return uiValue;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::Write(uint32 uiAddress, uint8 uiValue)
{
	CHCP65Device*	pcDevice;
	uint32			uiOffset;
	uint16			uiCanary;

	uiAddress &= 0xFFFFFF;
	if (!mbKernel || IsProcessBank0(uiAddress, false))
	{
		//The running stack's bottom, as the kernal told it (HCP65DebugPort.h): a user mode write with S below its canary,
		//or into it, has overflowed the stack.
		uiCanary = mcDebugPort.GetStackCanary(muiProcessID);
		if ((uiCanary != 0) && !mbKernel && ((mcMPU.GetS() < (uint32)uiCanary + HCP65_STACK_CANARY_SIZE) || (uiAddress - uiCanary < HCP65_STACK_CANARY_SIZE)))
		{
			mcDebugPort.StackOverflow(muiProcessID, mcMPU.GetProgramAddress(), mcMPU.GetS());
		}
		WriteMain(CheckUserWrite(UserAddress(uiAddress)), uiValue);
		return;
	}

	if (uiAddress >= 0x200000)
	{
		WriteMain(uiAddress, uiValue);
		return;
	}

	if (uiAddress < 0x100000)
	{
		if ((uiAddress >= HCP65_MPU_RAM_SIZE) != mbNativeLatch)
		{
			mpuiRAM[uiAddress & (HCP65_MPU_RAM_SIZE - 1)] = uiValue;
		}
		return;
	}

	pcDevice = DecodeDevice(uiAddress, &uiOffset);
	if (pcDevice)
	{
		pcDevice->CatchUp(mcMPU.NumCycles());
		pcDevice->Write(uiOffset, uiValue);
		UpdateInterrupts();
		EndChunk();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The memory a processor address is now (as Read and Write would find it),
// or NULL where it is a device, an empty socket or main memory no chip
// answers.  For a debugger, which
// must read and write without touching devices.  ROM can be written here.
//
//////////////////////////////////////////////////////////////////////////
uint8* CHCP65::MemoryAt(uint32 uiAddress)
{
	if (mbKernel && IsProcessBank0(uiAddress & 0xFFFFFF, false))
	{
		return MainMemoryAt(UserAddress(uiAddress & 0xFFFFFF));
	}
	return MemoryAt(uiAddress, mbKernel);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a kernel mode access to uiAddress goes to the process's bank 0:
// a data access (not a program fetch, bFetch) to bank 0 once native while
// the kernel hasn't claimed it (register 4; Kernal Mode Faults.txt 11).
// An interrupt's pushes and the RTI's pulls in the kernal's windows then
// land in the process's own stack, below its S.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::IsProcessBank0(uint32 uiAddress, bool bFetch) const
{
	return !mbBank0Claimed && mbNativeLatch && !bFetch && (uiAddress < 0x10000);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::IsBank0Claimed(void) const
{
	return mbBank0Claimed;
}


//////////////////////////////////////////////////////////////////////////
//
// Register 4's D0, written by the kernel: kernel mode's data accesses to
// bank 0 are the kernel's (claimed) or the process's.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetBank0Claimed(bool bClaimed)
{
	if (bClaimed != mbBank0Claimed)
	{
		mbBank0Claimed = bClaimed;
		UpdateMode();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// As MemoryAt, in kernel mode (bKernel) or user mode: the process's
// memory, by the remap table, whichever mode the processor is in.
//
//////////////////////////////////////////////////////////////////////////
uint8* CHCP65::MemoryAt(uint32 uiAddress, bool bKernel)
{
	uiAddress &= 0xFFFFFF;
	if (!bKernel)
	{
		return MainMemoryAt(UserAddress(uiAddress));
	}
	if (uiAddress >= 0x200000)
	{
		return MainMemoryAt(uiAddress);
	}
	if (uiAddress < 0x100000)
	{
		if ((uiAddress >= HCP65_MPU_RAM_SIZE) == mbNativeLatch)
		{
			return &mpuiROM[uiAddress & (HCP65_MPU_ROM_SIZE - 1)];
		}
		return &mpuiRAM[uiAddress & (HCP65_MPU_RAM_SIZE - 1)];
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The MPU looks at the mode's breakpoints, and in user mode the running
// process's too, and at the mode's data watches.  The kernal's copier
// (CHCP65DebugPort::IsCopier) isn't a process: none of user mode's are
// looked at while it runs.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::UseModeBreakpoints(void)
{
	if (mbKernel)
	{
		mcMPU.UseBreakpoints(&mcKernelBreakpoints);
	}
	else if (mcDebugPort.IsCopier(muiProcessID))
	{
		mcMPU.UseBreakpoints(NULL);
		mcMPU.UseWatches(NULL);
		return;
	}
	else
	{
		mcMPU.UseBreakpoints(&mcUserBreakpoints, mapcProcessBreakpoints[muiProcessID]);
	}
	mcMPU.UseWatches(GetModeDataWatches(mbKernel));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65::ReadByte(void* pvContext, uint32 uiAddress)
{
	return ((CHCP65*)pvContext)->Read(uiAddress);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::WriteByte(void* pvContext, uint32 uiAddress, uint8 uiValue)
{
	((CHCP65*)pvContext)->Write(uiAddress, uiValue);
}


//////////////////////////////////////////////////////////////////////////
//
// The ticks of a device's uiRate Hz clock completed by CPU cycle uiCycle.
// Whole seconds and the rest are taken apart, so it doesn't overflow.
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65::DeviceTick(uint64 uiCycle, uint64 uiRate)
{
	return (uiCycle / muiClockRate) * uiRate + ((uiCycle % muiClockRate) * uiRate) / muiClockRate;
}


//////////////////////////////////////////////////////////////////////////
//
// The first CPU cycle by which tick uiTick of a device's uiRate Hz clock
// has happened.
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65::CycleOfDeviceTick(uint64 uiTick, uint64 uiRate)
{
	return (uiTick / uiRate) * muiClockRate + ((uiTick % uiRate) * muiClockRate + uiRate - 1) / uiRate;
}


//////////////////////////////////////////////////////////////////////////
//
// The 32.768kHz crystal's (the timer's and the sound board's).
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65::CrystalTick(uint64 uiCycle)
{
	return DeviceTick(uiCycle, HCP65_CRYSTAL_RATE);
}


uint64 CHCP65::CycleOfCrystalTick(uint64 uiTick)
{
	return CycleOfDeviceTick(uiTick, HCP65_CRYSTAL_RATE);
}


//////////////////////////////////////////////////////////////////////////
//
// The Device Reset/Enable registers.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetDeviceEnables(uint32 uiEnables)
{
	int		i;
	bool	bHeld;

	muiDeviceEnables = uiEnables & 0xF00FE;
	for (i = 1; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (mapcDevices[i])
		{
			bHeld = (muiDeviceEnables & (1u << i)) == 0;
			if (bHeld != mapcDevices[i]->IsHeldInReset())
			{
				mapcDevices[i]->SetHeldInReset(bHeld);
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65::GetDeviceEnables(void) const
{
	return muiDeviceEnables;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::IsDeviceInterrupting(int iSlot)
{
	if ((iSlot < 1) || (iSlot >= HCP65_NUM_DEVICE_SLOTS) || !mapcDevices[iSlot])
	{
		return false;
	}
	return mapcDevices[iSlot]->IsInterrupting();
}


//////////////////////////////////////////////////////////////////////////
//
// Writing the depth can change the mode at once.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetInterruptDepth(uint8 uiDepth)
{
	muiInterruptDepth = (uint8)(uiDepth & 0x7F);
	UpdateMode();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65::GetInterruptDepth(void) const
{
	return muiInterruptDepth;
}


//////////////////////////////////////////////////////////////////////////
//
// The processor board's process ID register.  A physical watch's access
// held in the copier is shown once the kernal sets another process: Run
// returns after the instruction.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetProcessID(uint8 uiProcessID)
{
	muiProcessID = uiProcessID;
	UseModeBreakpoints();
	if (mbPhysicalHitHeld && !mcDebugPort.IsCopier(uiProcessID))
	{
		mbPhysicalHitHeld = false;
		StopRun();
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65::GetProcessID(void) const
{
	return muiProcessID;
}


//////////////////////////////////////////////////////////////////////////
//
// Instructions (opcode fetches) since the counter was last cleared.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65::GetInstructionCount(void) const
{
	return muiInstructions - muiInstructionsCleared;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::ClearInstructionCount(void)
{
	muiInstructionsCleared = muiInstructions;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::IsKernelMode(void) const
{
	return mbKernel;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65::IsNativeLatched(void) const
{
	return mbNativeLatch;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CFastW65C816* CHCP65::GetMPU(void)
{
	return &mcMPU;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CHCP65Registers* CHCP65::GetRegisters(void)
{
	return &mcRegisters;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CHCP65DebugPort* CHCP65::GetDebugPort(void)
{
	return &mcDebugPort;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8* CHCP65::GetMPURAM(void) const
{
	return mpuiRAM;
}


//////////////////////////////////////////////////////////////////////////
//
// Device 1: which window each memory socket's chips answer.  NULL for a
// processor without one (SetMemoryChannel).
//
//////////////////////////////////////////////////////////////////////////
CHCP65MemoryChannel* CHCP65::GetMemoryChannel(void)
{
	return (mapcDevices[HCP65_MEMORY_CHANNEL_SLOT] == &mcChannel) ? &mcChannel : NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether device 1 is the main memory channel (the default) or an empty
// slot, as on Mainboard Full's MPU1 and MPU2 (CHCP65Mainboard::
// HasMemoryChannel): there a read gives $FF and a write is lost, as at any
// empty socket.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetMemoryChannel(bool bHas)
{
	mapcDevices[HCP65_MEMORY_CHANNEL_SLOT] = bHas ? &mcChannel : NULL;
	MapMainMemory();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8* CHCP65::GetMPUROM(void) const
{
	return mpuiROM;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8* CHCP65::MainMemoryAt(uint32 uiPhysical)
{
	return mpcMain->At(uiPhysical);
}


//////////////////////////////////////////////////////////////////////////
//
// Main memory mapped again from the memory boards and the channel (the
// first processor's: CHCP65MainMemory::Map).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::MapMainMemory(void)
{
	mpcMain->Map();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65::NumCycles(void) const
{
	return mcMPU.NumCycles();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65::GetClockRate(void) const
{
	return muiClockRate;
}


//////////////////////////////////////////////////////////////////////////
//
// Init's clock, changed before the machine runs (the mainboard's
// ClockRate, as it plugs the boards in): the devices turn cycles into
// their own time with it as they go, so changing it on a running machine
// would move their times.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65::SetClockRate(uint64 uiClockRate)
{
	muiClockRate = uiClockRate;
}

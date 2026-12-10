#include <stdlib.h>
#include <string.h>
#include "BaseLib/PointerFunctions.h"
#include "BaseLib/MarkupTag.h"
#include "BaseLib/XMLWriter.h"
#include "HCP65.h"
#include "HCP65Mainboard.h"
#include "HCP65Coprocessor.h"
#include "EmulatorDebugLib/DebugProfiler.h"
#include "EmulatorDebugLib/FlatW65C816DebugTarget.h"


//////////////////////////////////////////////////////////////////////////
//
// iFitted coprocessors (0 to 4) clocked at uiClockRate.  The memory starts
// as zeros, every coprocessor stopped and held in reset with its memory on
// the main bus.  The ROM's registers are the schematic's (DeviceROM
// --names, CoprocessorBoard.xml).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::Init(int iFitted, uint64 uiClockRate)
{
	SHCP65Coprocessor*	psCoprocessor;
	int					i;

	CHCP65Device::Init(HCP65_SMALL_SLOT_SIZE);

	mcROM.Init(HCP65_COPROCESSOR_BOARD_NAME, HCP65_DEVICE_MANUFACTURER, 0, DEVICE_BUS_32KB, DEVICE_MAIN_BUS_WINDOW_A | DEVICE_MAIN_BUS_WINDOW_B | DEVICE_MAIN_BUS_PRIVATE, HCP65_COPROCESSOR_DRIVER);
	mcROM.AddRegister(HCP65_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_CLEAR_INTERRUPT, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, DEVICE_REGISTER_READ);
	mcROM.AddRegister(HCP65_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, DEVICE_REGISTER_READ);
	mcROM.AddRegister(HCP65_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_LOW, DEVICE_REGISTER_READ);
	mcROM.AddRegister(HCP65_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_CLEAR_0, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_HIGH, DEVICE_REGISTER_READ);
	mcROM.AddRegister(HCP65_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_CLEAR_0 + 1, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_CLEAR_0 + 2, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_CLEAR_0 + 3, DEVICE_REGISTER_WRITE);

	for (i = 0; i < HCP65_COPROCESSOR_MAX; i++)
	{
		psCoprocessor = &masCoprocessors[i];
		psCoprocessor->puiMemory = (uint8*)calloc(1, HCP65_COPROCESSOR_MEMORY_SIZE);
		psCoprocessor->pcBoard = this;
		psCoprocessor->iIndex = i;
		psCoprocessor->cMPU.Init(ReadByte, WriteByte, psCoprocessor, psCoprocessor->puiMemory, HCP65_COPROCESSOR_MEMORY_SIZE);
		psCoprocessor->cMPU.SetHole(HCP65_COPROCESSOR_INTERRUPT_ADDRESS, HCP65_COPROCESSOR_MEMORY_SIZE);
		psCoprocessor->cMPU.SetMirror(HCP65_COPROCESSOR_MEMORY_SIZE);
		psCoprocessor->iOwed = 0;
		psCoprocessor->bInterrupt = false;
		psCoprocessor->bInReset = true;
		psCoprocessor->bHit = false;
		psCoprocessor->pcProfiler = NULL;
	}
	miStepping = -1;
	mbStepped = false;
	miFitted = ((iFitted >= 0) && (iFitted <= HCP65_COPROCESSOR_MAX)) ? iFitted : HCP65_COPROCESSOR_MAX;
	muiClockRate = (uiClockRate != 0) ? uiClockRate : HCP65_COPROCESSOR_CLOCK_RATE;
	muiCycle = 0;
	muiTick = 0;
	ResetControl();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::Kill(void)
{
	int		i;

	for (i = 0; i < HCP65_COPROCESSOR_MAX; i++)
	{
		masCoprocessors[i].cMPU.Kill();
		SafeFree(masCoprocessors[i].puiMemory);
	}
	CHCP65Device::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Coprocessors="n" (0 to 4, 4 if it isn't there) and ClockRate="Hz"
// (HCP65_COPROCESSOR_CLOCK_RATE if it isn't there).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65CoprocessorBoard::LoadXML(CMarkupTag* pcTag, const char* szDirectory, CChars* pszError)
{
	uint32	uiFitted;
	uint32	uiClockRate;

	if (!HCP65XMLNumber(pcTag, "Coprocessors", false, HCP65_COPROCESSOR_MAX, HCP65_COPROCESSOR_MAX, &uiFitted, pszError))
	{
		return false;
	}
	if (!HCP65XMLNumber(pcTag, "ClockRate", false, 0xFFFFFFFF, HCP65_COPROCESSOR_CLOCK_RATE, &uiClockRate, pszError))
	{
		return false;
	}
	if (uiClockRate == 0)
	{
		return HCP65XMLError(pszError, pcTag, "Bad number in ", "ClockRate");
	}
	SetFitted((int)uiFitted);
	SetClockRate(uiClockRate);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::SaveXML(CXMLWriter* pcWriter)
{
	pcWriter->Attribute("Coprocessors", (int32)miFitted);
	pcWriter->Attribute("ClockRate", (int32)muiClockRate);
}


//////////////////////////////////////////////////////////////////////////
//
// Below $400 the device ROM; from $400 the registers, where A3 and A4 are
// low.  Nothing else drives the bus.
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65CoprocessorBoard::Read(uint32 uiOffset)
{
	if (uiOffset < HCP65_COPROCESSOR_REGISTERS)
	{
		return mcROM.Read(uiOffset);
	}
	if (uiOffset >= HCP65_COPROCESSOR_REGISTERS_END)
	{
		return 0xFF;
	}
	return ReadRegister(uiOffset & HCP65_COPROCESSOR_DECODE);
}


//////////////////////////////////////////////////////////////////////////
//
// The device ROM is flash.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::Write(uint32 uiOffset, uint8 uiValue)
{
	if ((uiOffset >= HCP65_COPROCESSOR_REGISTERS) && (uiOffset < HCP65_COPROCESSOR_REGISTERS_END))
	{
		WriteRegister(uiOffset & HCP65_COPROCESSOR_DECODE, uiValue);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65CoprocessorBoard::ReadRegister(uint32 uiRegister)
{
	uint8	uiValue;
	int		i;

	switch (uiRegister)
	{
	case HCP65_COPROCESSOR_FLAGS:
		uiValue = (uint8)(muiFlags & 0x3F);
		if (mbEnable)
		{
			uiValue |= HCP65_COPROCESSOR_FLAG_ENABLE;
		}
		if (IsInterrupting())
		{
			uiValue |= HCP65_COPROCESSOR_FLAG_INTERRUPT;
		}
		return uiValue;

	case HCP65_COPROCESSOR_REGISTER:
		return muiRegister;

	case HCP65_COPROCESSOR_STATE_LOW:
		uiValue = 0;
		for (i = 0; i < miFitted; i++)
		{
			if (masCoprocessors[i].bInterrupt)
			{
				uiValue |= (uint8)(1 << i);
			}
		}
		return uiValue;

	case HCP65_COPROCESSOR_STATE_HIGH:
		return (uint8)((1 << miFitted) - 1);

	default:
		return 0xFF;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Held in reset, the Flags and the Register are held as the reset leaves
// them; Clear n still clears.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::WriteRegister(uint32 uiRegister, uint8 uiValue)
{
	uint8	uiOld;

	switch (uiRegister)
	{
	case HCP65_COPROCESSOR_CLEAR_INTERRUPT:
		//The latch is set again on the next Main CLK while any INT n is.
		break;

	case HCP65_COPROCESSOR_FLAGS:
		if (!mbHeldInReset)
		{
			muiFlags = (uint8)(uiValue & ~HCP65_COPROCESSOR_FLAG_ENABLE);
			mbEnable = (uiValue & HCP65_COPROCESSOR_FLAG_ENABLE) != 0;
			UpdateResets();
		}
		break;

	case HCP65_COPROCESSOR_REGISTER:
		if (!mbHeldInReset)
		{
			uiOld = muiRegister;
			muiRegister = uiValue;
			ControlChanged(uiOld);
		}
		break;

	case HCP65_COPROCESSOR_CLEAR_0:
	case HCP65_COPROCESSOR_CLEAR_0 + 1:
	case HCP65_COPROCESSOR_CLEAR_0 + 2:
	case HCP65_COPROCESSOR_CLEAR_0 + 3:
		masCoprocessors[uiRegister - HCP65_COPROCESSOR_CLEAR_0].bInterrupt = false;
		break;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// ~Reset: every coprocessor stopped and held in reset with its memory on
// the main bus, INT0-3 and Enable cleared.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::Reset(void)
{
	uint8	uiOld;

	uiOld = muiRegister;
	ResetControl();
	ControlChanged(uiOld);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::ResetControl(void)
{
	int		i;

	muiFlags = 0;
	mbEnable = false;
	muiRegister = 0xFF;
	for (i = 0; i < HCP65_COPROCESSOR_MAX; i++)
	{
		masCoprocessors[i].bInterrupt = false;
		masCoprocessors[i].bInReset = true;
		masCoprocessors[i].iOwed = 0;
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::SetHeldInReset(bool bHeld)
{
	CHCP65Device::SetHeldInReset(bHeld);
}


//////////////////////////////////////////////////////////////////////////
//
// The Register was uiOldRegister: a change of CAccess moves the window's
// memory.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::ControlChanged(uint8 uiOldRegister)
{
	if (((uiOldRegister ^ muiRegister) & HCP65_COPROCESSOR_ACCESS) && mpcHCP65)
	{
		mpcHCP65->MapMainMemory();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A coprocessor whose C~Reset is low is in reset: it reads its reset
// vector when it next runs.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::UpdateResets(void)
{
	int		i;

	for (i = 0; i < HCP65_COPROCESSOR_MAX; i++)
	{
		if (!(muiFlags & (1 << i)))
		{
			masCoprocessors[i].bInReset = true;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Coprocessor n runs while it is fitted, its clock runs (CRun n = 0), its
// C~Reset is high and it has its memory (CAccess n = 0).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65CoprocessorBoard::IsRunning(int iCoprocessor)
{
	if ((iCoprocessor < 0) || (iCoprocessor >= miFitted) || mbHeldInReset)
	{
		return false;
	}
	return !(muiRegister & (1 << (iCoprocessor + HCP65_COPROCESSOR_RUN_SHIFT))) && !(muiRegister & (1 << iCoprocessor)) && (muiFlags & (1 << iCoprocessor));
}


//////////////////////////////////////////////////////////////////////////
//
// The main bus has coprocessor n's memory (CAccess n = 1).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65CoprocessorBoard::HasAccess(int iCoprocessor)
{
	return (iCoprocessor >= 0) && (iCoprocessor < miFitted) && (muiRegister & (1 << iCoprocessor));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65CoprocessorBoard::IsInterruptSet(int iCoprocessor)
{
	return (iCoprocessor >= 0) && (iCoprocessor < miFitted) && masCoprocessors[iCoprocessor].bInterrupt;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65CoprocessorBoard::AnyRunning(void)
{
	int		i;

	for (i = 0; i < miFitted; i++)
	{
		if (IsRunning(i))
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Each running coprocessor runs its clock's share of the CPU's cycles up
// to uiCycle.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::CatchUp(uint64 uiCycle)
{
	SHCP65Coprocessor*	psCoprocessor;
	uint64				uiTick;
	int64				iTicks;
	int					i;

	if (!mpcHCP65 || (uiCycle <= muiCycle))
	{
		return;
	}
	uiTick = mpcHCP65->DeviceTick(uiCycle, muiClockRate);
	iTicks = (int64)(uiTick - muiTick);
	muiCycle = uiCycle;
	muiTick = uiTick;
	for (i = 0; i < miFitted; i++)
	{
		psCoprocessor = &masCoprocessors[i];
		if (IsRunning(i))
		{
			psCoprocessor->iOwed += iTicks;
			RunCoprocessor(psCoprocessor);
		}
		else
		{
			psCoprocessor->iOwed = 0;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Runs psCoprocessor until it has made up the cycles it owes (finishing
// the instruction that crosses the end) or it stops.  One coming out of
// reset reads its reset vector first.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::RunCoprocessor(SHCP65Coprocessor* psCoprocessor)
{
	CFastW65C816*	pcMPU;
	uint64			uiBefore;
	uint64			uiRun;

	pcMPU = &psCoprocessor->cMPU;
	if (psCoprocessor->bInReset)
	{
		psCoprocessor->bInReset = false;
		uiBefore = pcMPU->NumCycles();
		pcMPU->Reset();
		psCoprocessor->iOwed -= (int64)(pcMPU->NumCycles() - uiBefore);
	}
	if (psCoprocessor->iIndex == miStepping)
	{
		StepCoprocessor(psCoprocessor);
		return;
	}
	if (psCoprocessor->pcProfiler)
	{
		RunProfiled(psCoprocessor);
		return;
	}
	while ((psCoprocessor->iOwed > 0) && !pcMPU->IsStopped())
	{
		uiBefore = pcMPU->NumCycles();
		pcMPU->Run((size)(psCoprocessor->iOwed / 4 + 1));
		uiRun = pcMPU->NumCycles() - uiBefore;
		psCoprocessor->iOwed -= (int64)uiRun;
		if (pcMPU->IsAtBreakpoint() || pcMPU->IsAtWatch())
		{
			Hit(psCoprocessor);
			break;
		}
		if (uiRun == 0)
		{
			break;
		}
	}
	if (pcMPU->IsStopped())
	{
		psCoprocessor->iOwed = 0;
	}
}

//////////////////////////////////////////////////////////////////////////
//
// The coprocessor being stepped (SetStepping) runs one instruction if it
// owes the cycles for one, and the CPU's run stops after it.  At a
// breakpoint it doesn't run it, unless it stopped there last; one that
// read or wrote a watched address is a hit too.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::StepCoprocessor(SHCP65Coprocessor* psCoprocessor)
{
	CFastW65C816*	pcMPU;
	uint64			uiBefore;
	bool			bStepped;

	pcMPU = &psCoprocessor->cMPU;
	if ((psCoprocessor->iOwed <= 0) || pcMPU->IsStopped())
	{
		if (pcMPU->IsStopped())
		{
			psCoprocessor->iOwed = 0;
		}
		return;
	}
	uiBefore = pcMPU->NumCycles();
	bStepped = StepOne(psCoprocessor);
	psCoprocessor->iOwed -= (int64)(pcMPU->NumCycles() - uiBefore);
	mbStepped = true;
	if ((!bStepped && pcMPU->IsAtBreakpoint()) || pcMPU->IsAtWatch())
	{
		Hit(psCoprocessor);
	}
	else if (mpcHCP65)
	{
		mpcHCP65->StopRun();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// RunCoprocessor's while its space's program is counted: an instruction
// at a time, each described to the profiler (StepOne).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::RunProfiled(SHCP65Coprocessor* psCoprocessor)
{
	CFastW65C816*	pcMPU;
	uint64			uiBefore;
	uint64			uiRun;
	bool			bStepped;

	pcMPU = &psCoprocessor->cMPU;
	while ((psCoprocessor->iOwed > 0) && !pcMPU->IsStopped())
	{
		uiBefore = pcMPU->NumCycles();
		bStepped = StepOne(psCoprocessor);
		uiRun = pcMPU->NumCycles() - uiBefore;
		psCoprocessor->iOwed -= (int64)uiRun;
		if (!bStepped && (pcMPU->IsAtBreakpoint() || pcMPU->IsAtWatch()))
		{
			Hit(psCoprocessor);
			break;
		}
		if (uiRun == 0)
		{
			break;
		}
	}
	if (pcMPU->IsStopped())
	{
		psCoprocessor->iOwed = 0;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// One step of psCoprocessor's, described to its profiler if it has one:
// its opcode read from its memory, where its address is in the 1MB.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65CoprocessorBoard::StepOne(SHCP65Coprocessor* psCoprocessor)
{
	uint32	uiAddress;

	if (!psCoprocessor->pcProfiler)
	{
		return psCoprocessor->cMPU.Step();
	}
	uiAddress = psCoprocessor->cMPU.GetProgramAddress() % HCP65_COPROCESSOR_MEMORY_SIZE;
	return StepW65C816Profiled(&psCoprocessor->cMPU, psCoprocessor->puiMemory[uiAddress], psCoprocessor->pcProfiler);
}


//////////////////////////////////////////////////////////////////////////
//
// For a debugger: coprocessor iCoprocessor's space's program is counted
// by pcProfiler, NULL when it isn't.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::SetProfiler(int iCoprocessor, CDebugProfiler* pcProfiler)
{
	if ((iCoprocessor >= 0) && (iCoprocessor < HCP65_COPROCESSOR_MAX))
	{
		masCoprocessors[iCoprocessor].pcProfiler = pcProfiler;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// psCoprocessor stopped at one of its breakpoints: the CPU's run stops
// after the instruction it is in, so the whole computer stops.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::Hit(SHCP65Coprocessor* psCoprocessor)
{
	psCoprocessor->bHit = true;
	if (mpcHCP65)
	{
		mpcHCP65->StopRun();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// For a debugger (CHCP65DebugTarget): whether coprocessor iCoprocessor
// stopped at a breakpoint or after a watched access since ClearHits; which one is stepped (-1 for
// none); whether it ran an instruction since TakeStepped last asked.
//
//////////////////////////////////////////////////////////////////////////
CHCP65CoprocessorBoard* CHCP65CoprocessorBoard::AsCoprocessorBoard(void)	{ return this; }


bool CHCP65CoprocessorBoard::IsHit(int iCoprocessor)
{
	return (iCoprocessor >= 0) && (iCoprocessor < miFitted) && masCoprocessors[iCoprocessor].bHit;
}


void CHCP65CoprocessorBoard::ClearHits(void)
{
	int		i;

	for (i = 0; i < HCP65_COPROCESSOR_MAX; i++)
	{
		masCoprocessors[i].bHit = false;
	}
}


void CHCP65CoprocessorBoard::SetStepping(int iCoprocessor)
{
	miStepping = iCoprocessor;
	mbStepped = false;
}


bool CHCP65CoprocessorBoard::TakeStepped(void)
{
	bool	bStepped;

	bStepped = mbStepped;
	mbStepped = false;
	return bStepped;
}


//////////////////////////////////////////////////////////////////////////
//
// While a coprocessor runs and the board may interrupt, the run is cut
// every HCP65_COPROCESSOR_QUANTUM cycles so the CPU sees an INT soon; and
// while one with a breakpoint enabled or a watch runs, so the computer
// stops soon after it reaches it.
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65CoprocessorBoard::NextEvent(void)
{
	if (!mpcHCP65 || mbHeldInReset)
	{
		return HCP65_NEVER;
	}
	if ((mbEnable && (muiFlags & HCP65_COPROCESSOR_FLAG_INTERRUPT) && AnyRunning()) || AnyRunningDebugged())
	{
		return muiCycle + HCP65_COPROCESSOR_QUANTUM;
	}
	return HCP65_NEVER;
}


//////////////////////////////////////////////////////////////////////////
//
// A running coprocessor has a breakpoint enabled or a data watch.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65CoprocessorBoard::AnyRunningDebugged(void)
{
	int		i;

	for (i = 0; i < miFitted; i++)
	{
		if (IsRunning(i) && (masCoprocessors[i].cMPU.GetBreakpoints()->AnyEnabled() || masCoprocessors[i].cMPU.GetWatches()->Any()))
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Flags & Interrupt: Enable and the interrupt enable on, and any INT n.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65CoprocessorBoard::IsInterrupting(void)
{
	int		i;

	if (mbHeldInReset || !mbEnable || !(muiFlags & HCP65_COPROCESSOR_FLAG_INTERRUPT))
	{
		return false;
	}
	for (i = 0; i < miFitted; i++)
	{
		if (masCoprocessors[i].bInterrupt)
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The window: chip 0 (window A) is coprocessors 0 and 1, chip 1 (window B)
// 2 and 3, 16 banks each.  A coprocessor's banks answer while the main bus
// has its memory.
//
//////////////////////////////////////////////////////////////////////////
uint8* CHCP65CoprocessorBoard::GetMemoryChipBank(int iChip, int iBank)
{
	int		iCoprocessor;

	if ((iChip < 0) || (iChip > 1) || (iBank < 0) || (iBank >= 2 * HCP65_COPROCESSOR_MEMORY_BANKS))
	{
		return NULL;
	}
	iCoprocessor = iChip * 2 + iBank / HCP65_COPROCESSOR_MEMORY_BANKS;
	if (!HasAccess(iCoprocessor))
	{
		return NULL;
	}
	return &masCoprocessors[iCoprocessor].puiMemory[(size)(iBank % HCP65_COPROCESSOR_MEMORY_BANKS) << 16];
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int CHCP65CoprocessorBoard::NumFitted(void) const
{
	return miFitted;
}


//////////////////////////////////////////////////////////////////////////
//
// The coprocessors fitted are 0 to iFitted - 1.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::SetFitted(int iFitted)
{
	if ((iFitted < 0) || (iFitted > HCP65_COPROCESSOR_MAX))
	{
		return;
	}
	miFitted = iFitted;
	if (mpcHCP65)
	{
		mpcHCP65->MapMainMemory();
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65CoprocessorBoard::GetClockRate(void) const
{
	return muiClockRate;
}


//////////////////////////////////////////////////////////////////////////
//
// The coprocessors' clock from now on.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::SetClockRate(uint64 uiClockRate)
{
	if (uiClockRate == 0)
	{
		return;
	}
	muiClockRate = uiClockRate;
	muiTick = mpcHCP65 ? mpcHCP65->DeviceTick(muiCycle, muiClockRate) : 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CFastW65C816* CHCP65CoprocessorBoard::GetMPU(int iCoprocessor)
{
	return ((iCoprocessor >= 0) && (iCoprocessor < HCP65_COPROCESSOR_MAX)) ? &masCoprocessors[iCoprocessor].cMPU : NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Coprocessor n's 1MB, whoever has it.
//
//////////////////////////////////////////////////////////////////////////
uint8* CHCP65CoprocessorBoard::GetMemory(int iCoprocessor)
{
	return ((iCoprocessor >= 0) && (iCoprocessor < HCP65_COPROCESSOR_MAX)) ? masCoprocessors[iCoprocessor].puiMemory : NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The Coprocessor Support's decode of $FFFFF on the coprocessor's bus.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBoard::Touched(SHCP65Coprocessor* psCoprocessor)
{
	psCoprocessor->bInterrupt = true;
}


//////////////////////////////////////////////////////////////////////////
//
// The coprocessor's accesses to the hole at $xF:FFFF: its memory, and its
// INT set.
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65CoprocessorBoard::ReadByte(void* pvContext, uint32 uiAddress)
{
	SHCP65Coprocessor*	psCoprocessor;

	psCoprocessor = (SHCP65Coprocessor*)pvContext;
	uiAddress &= HCP65_COPROCESSOR_MEMORY_SIZE - 1;
	if (uiAddress == HCP65_COPROCESSOR_INTERRUPT_ADDRESS)
	{
		psCoprocessor->pcBoard->Touched(psCoprocessor);
	}
	return psCoprocessor->puiMemory[uiAddress];
}


void CHCP65CoprocessorBoard::WriteByte(void* pvContext, uint32 uiAddress, uint8 uiValue)
{
	SHCP65Coprocessor*	psCoprocessor;

	psCoprocessor = (SHCP65Coprocessor*)pvContext;
	uiAddress &= HCP65_COPROCESSOR_MEMORY_SIZE - 1;
	if (uiAddress == HCP65_COPROCESSOR_INTERRUPT_ADDRESS)
	{
		psCoprocessor->pcBoard->Touched(psCoprocessor);
	}
	psCoprocessor->puiMemory[uiAddress] = uiValue;
}

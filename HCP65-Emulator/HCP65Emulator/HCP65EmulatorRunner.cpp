#include <stdio.h>
#include "HCP65Lib/HCP65.h"
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65Machine.h"
#include "EmulatorDebugLib/EmulatorDebugger.h"
#include "HCP65EmulatorRunner.h"


//////////////////////////////////////////////////////////////////////////
//
// pcDebugger runs the HCP65 if it's enabled, which is known before Start.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::Init(CHCP65* pcHCP65, CEmulatorDebugger* pcDebugger)
{
	CEmulatorRunner::Init(pcDebugger);
	mpcHCP65 = pcHCP65;
	mpcMachine = NULL;
	mbExitWhenDone = false;
	muiDoneCycles = 0;
	mbDone = false;
	miExitCode = 0;
	mbPointerLive = false;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::Kill(void)
{
	CEmulatorRunner::Kill();
	mpcHCP65 = NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Before Start.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::SetExitWhenDone(bool bExitWhenDone)
{
	mbExitWhenDone = bExitWhenDone;
}


//////////////////////////////////////////////////////////////////////////
//
// The machine whose processors run together, the HCP65 the first of them;
// before Start.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::SetMachine(CHCP65Machine* pcMachine)
{
	mpcMachine = pcMachine;
}


//////////////////////////////////////////////////////////////////////////
//
// The HCP65's time is its cycles, the first processor's.
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65EmulatorRunner::GetClockRate(void)
{
	return mpcHCP65->GetClockRate();
}


uint64 CHCP65EmulatorRunner::NumTicks(void)
{
	return mpcHCP65->NumCycles();
}


//////////////////////////////////////////////////////////////////////////
//
// The machine's processors together, or the one there is.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::RunMachine(uint64 uiCycles)
{
	if (mpcMachine)
	{
		mpcMachine->Run(uiCycles);
	}
	else
	{
		mpcHCP65->Run(uiCycles);
	}
}


void CHCP65EmulatorRunner::ResetMachine(void)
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
// Whether nothing can run: the processor, or every processor of the
// machine, is stopped (or held in reset).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65EmulatorRunner::IsStopped(void)
{
	return mpcMachine ? mpcMachine->IsStopped() : mpcHCP65->IsStopped();
}


//////////////////////////////////////////////////////////////////////////
//
// The start up program's exit code, if the thread finished because the
// HCP65's programs had all ended.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65EmulatorRunner::GetExitCode(int* piExitCode)
{
	bool	bDone;

	mcMutex.Lock();
	bDone = mbDone;
	*piExitCode = miExitCode;
	mcMutex.Unlock();
	return bDone;
}


//////////////////////////////////////////////////////////////////////////
//
// Not while the thread is paused or has finished: the kernal's pointer
// stands still then.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65EmulatorRunner::IsPointerLive(void)
{
	bool	bLive;

	mcMutex.Lock();
	bLive = mbPointerLive && !mbIdle;
	mcMutex.Unlock();
	return bLive;
}


//////////////////////////////////////////////////////////////////////////
//
// On the thread, after each run: IsPointerLive's, from MPU0's debug port
// (the one the mouse follows).  The processor stopped, or a debugger
// having it stopped, stops the pointer.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::SeePointer(void)
{
	bool	bLive;

	bLive = mpcHCP65->GetDebugPort()->IsPointerShown() && !mpcHCP65->IsStopped();
	if (bLive && mpcDebugger && mpcDebugger->IsEnabled())
	{
		bLive = mpcDebugger->IsRunning();
	}
	mcMutex.Lock();
	mbPointerLive = bLive;
	mcMutex.Unlock();
}


//////////////////////////////////////////////////////////////////////////
//
// A program's stack went below its canary (HCP65DebugPort.h, the kernal's
// HCP65_DEBUG_STACK): the error stream says where, on each processor, as
// it happens; the kernal only finds it at the program's next call.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::ReportStackOverflows(void)
{
	SHCP65StackOverflow	sOverflow;
	CHCP65*				pcHCP65;
	int					iProcessors;
	int					i;

	iProcessors = mpcMachine ? mpcMachine->NumProcessors() : 1;
	for (i = 0; i < iProcessors; i++)
	{
		pcHCP65 = mpcMachine ? mpcMachine->GetProcessor(i) : mpcHCP65;
		while (pcHCP65 && pcHCP65->GetDebugPort()->TakeStackOverflow(&sOverflow))
		{
			fprintf(stderr, "Stack overflow: MPU%d process $%02X wrote with S $%04X, below its stack's canary at $%04X, at $%06X.\n", i, (unsigned)sOverflow.uiProcess, (unsigned)sOverflow.uiS, (unsigned)sOverflow.uiCanary, (unsigned)sOverflow.uiAddress);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the emulator is to exit when done and is: the HCP65's programs
// have all ended (the start up program's exit code is kept) and
// HCP65_EMULATOR_DONE_MS more of its time has run, or the processor has
// stopped (the kernal stops when a start up fails: exit code 1 if no
// program ended).  A program started again in that time starts it again.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65EmulatorRunner::IsDone(void)
{
	int		iExitCode;
	bool	bFinished;
	bool	bDone;

	ReportStackOverflows();
	SeePointer();
	if (!mbExitWhenDone)
	{
		return false;
	}
	bFinished = mpcHCP65->GetDebugPort()->HasFinished(&iExitCode);
	if (mpcHCP65->IsStopped())
	{
		bDone = true;
		if (!bFinished)
		{
			iExitCode = 1;
		}
	}
	else if (!bFinished)
	{
		muiDoneCycles = 0;
		return false;
	}
	else
	{
		if (muiDoneCycles == 0)
		{
			muiDoneCycles = mpcHCP65->NumCycles() + (mpcHCP65->GetClockRate() * HCP65_EMULATOR_DONE_MS) / 1000;
		}
		bDone = mpcHCP65->NumCycles() >= muiDoneCycles;
	}
	if (bDone)
	{
		mcMutex.Lock();
		mbDone = true;
		miExitCode = iExitCode;
		mcMutex.Unlock();
	}
	return bDone;
}

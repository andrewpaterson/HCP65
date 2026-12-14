#include <stdio.h>
#include "BaseLib/Timer.h"
#include "HCP65Lib/HCP65.h"
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65Machine.h"
#include "EmulatorDebugLib/EmulatorDebugger.h"
#include "HCP65EmulatorRunner.h"


//How long the thread sleeps when there's nothing for the HCP65 to run yet.
#define HCP65_EMULATOR_IDLE_MS		1


//////////////////////////////////////////////////////////////////////////
//
// pcDebugger runs the HCP65 if it's enabled, which is known before Start.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::Init(CHCP65* pcHCP65, CEmulatorDebugger* pcDebugger)
{
	mpcHCP65 = pcHCP65;
	mpcMachine = NULL;
	mpcDebugger = pcDebugger;
	mcThread.Init();
	mcMutex.Init();
	mcChanged.Init();
	miPauses = 0;
	mbIdle = true;
	mbStop = false;
	mbFinished = false;
	miStartTime = -1;
	muiStartCycles = 0;
	mbExitWhenDone = false;
	mbFast = false;
	muiDoneCycles = 0;
	mbDone = false;
	miExitCode = 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::Kill(void)
{
	Stop();
	mcThread.Kill();
	mcChanged.Kill();
	mcMutex.Kill();
	mpcDebugger = NULL;
	mpcHCP65 = NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The thread isn't idle from here, so that a Pause before it gets going
// waits for it.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65EmulatorRunner::Start(void)
{
	mcMutex.Lock();
	mbIdle = false;
	mbStop = false;
	mbFinished = false;
	mcMutex.Unlock();
	miStartTime = -1;

	if (!mcThread.Start(ThreadFunction, this))
	{
		mcMutex.Lock();
		mbIdle = true;
		mcChanged.WakeAll();
		mcMutex.Unlock();
		return false;
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Returns once the thread has stopped.  Nothing happens if it wasn't
// started.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::Stop(void)
{
	mcMutex.Lock();
	mbStop = true;
	mcChanged.WakeAll();
	mcMutex.Unlock();
	mcThread.Join();
}


//////////////////////////////////////////////////////////////////////////
//
// Returns once the HCP65 isn't running.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::Pause(void)
{
	mcMutex.Lock();
	miPauses++;
	while (!mbIdle)
	{
		mcChanged.Wait(&mcMutex);
	}
	mcMutex.Unlock();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::Resume(void)
{
	mcMutex.Lock();
	if (miPauses > 0)
	{
		miPauses--;
	}
	mcChanged.WakeAll();
	mcMutex.Unlock();
}


//////////////////////////////////////////////////////////////////////////
//
// Through the debugger, if there is one, so that it can tell its client.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::Reset(void)
{
	Pause();
	if (mpcDebugger && mpcDebugger->IsEnabled())
	{
		mpcDebugger->Reset();
	}
	else if (mpcMachine)
	{
		mpcMachine->Reset();
	}
	else
	{
		mpcHCP65->Reset();
	}
	Resume();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65EmulatorRunner::IsFinished(void)
{
	bool	bFinished;

	mcMutex.Lock();
	bFinished = mbFinished;
	mcMutex.Unlock();
	return bFinished;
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
// Before Start.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::SetFast(bool bFast)
{
	mbFast = bFast;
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
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::ThreadFunction(void* pvRunner)
{
	((CHCP65EmulatorRunner*)pvRunner)->Run();
}


//////////////////////////////////////////////////////////////////////////
//
// The thread: it runs the HCP65 until it's stopped or the debugger says
// the emulator should close.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65EmulatorRunner::Run(void)
{
	bool	bFinished;

	bFinished = false;
	while (WaitWhilePaused())
	{
		if (!RunDue())
		{
			bFinished = true;
			break;
		}
	}

	mcMutex.Lock();
	mbIdle = true;
	mbFinished = bFinished;
	mcChanged.WakeAll();
	mcMutex.Unlock();
}


//////////////////////////////////////////////////////////////////////////
//
// While there's a pause the thread is idle, which lets Pause return.  The
// clock starts again after one.  False once the thread is to stop.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65EmulatorRunner::WaitWhilePaused(void)
{
	bool	bPaused;
	bool	bRun;

	bPaused = false;
	mcMutex.Lock();
	while ((miPauses > 0) && !mbStop)
	{
		if (!mbIdle)
		{
			mbIdle = true;
			mcChanged.WakeAll();
		}
		bPaused = true;
		mcChanged.Wait(&mcMutex);
	}
	bRun = !mbStop;
	if (bRun)
	{
		mbIdle = false;
	}
	mcMutex.Unlock();

	if (bPaused)
	{
		miStartTime = -1;
	}
	return bRun;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs the HCP65 for the cycles due, or sleeps if there are none.  The
// debugger reads its messages either way, and while it has the HCP65
// stopped the clock starts again from where it was when it runs again.
// False when the debugger says the emulator should close, or it is to
// exit when done and it is (IsDone).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65EmulatorRunner::RunDue(void)
{
	uint64	uiCycles;
	bool	bResult;

	if (mpcDebugger && mpcDebugger->IsEnabled())
	{
		uiCycles = 0;
		if (mpcDebugger->IsRunning())
		{
			uiCycles = CyclesDue(GetDebugTickCount());
		}
		else
		{
			miStartTime = -1;
		}
		bResult = mpcDebugger->Tick(uiCycles);
		if (uiCycles == 0)
		{
			ThreadSleep(HCP65_EMULATOR_IDLE_MS);
		}
		return bResult && !IsDone();
	}

	uiCycles = IsStopped() ? 0 : CyclesDue(GetDebugTickCount());
	if (uiCycles == 0)
	{
		ThreadSleep(HCP65_EMULATOR_IDLE_MS);
	}
	else if (mpcMachine)
	{
		mpcMachine->Run(uiCycles);
	}
	else
	{
		mpcHCP65->Run(uiCycles);
	}
	return !IsDone();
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


//////////////////////////////////////////////////////////////////////////
//
// The cycles to run for the HCP65's clock to be where it should be by
// iNow, at most HCP65_EMULATOR_MAX_RUN_MS of its time.
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65EmulatorRunner::CyclesDue(int64 iNow)
{
	uint64	uiClockRate;
	uint64	uiTarget;
	uint64	uiCycles;
	uint64	uiMaxCycles;

	uiClockRate = mpcHCP65->GetClockRate();
	if (miStartTime < 0)
	{
		miStartTime = iNow;
		muiStartCycles = mpcHCP65->NumCycles();
	}

	uiMaxCycles = (uiClockRate * HCP65_EMULATOR_MAX_RUN_MS) / 1000;
	if (mbFast)
	{
		//As much at once as ever, at once; the clock starts again from here if it stops being fast.
		miStartTime = iNow;
		muiStartCycles = mpcHCP65->NumCycles() + uiMaxCycles;
		return uiMaxCycles;
	}

	uiTarget = muiStartCycles + (uiClockRate * (uint64)(iNow - miStartTime)) / 1000;
	if (uiTarget <= mpcHCP65->NumCycles())
	{
		return 0;
	}
	uiCycles = uiTarget - mpcHCP65->NumCycles();
	if (uiCycles > uiMaxCycles)
	{
		//The host can't keep up: the HCP65's time falls behind (the start goes back by the cycles not run, so the next
		//target is from where it got to; it may wrap, but the targets made from it don't).
		muiStartCycles -= uiCycles - uiMaxCycles;
		uiCycles = uiMaxCycles;
	}
	return uiCycles;
}

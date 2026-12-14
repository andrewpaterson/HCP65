#ifndef __HCP65_EMULATOR_RUNNER_H__
#define __HCP65_EMULATOR_RUNNER_H__
#include "BaseLib/ConditionVariable.h"
#include "BaseLib/Mutex.h"
#include "BaseLib/NativeThread.h"
#include "BaseLib/PrimitiveTypes.h"
#include "BaseLib/ThreadRole.h"


THREAD_NAME(Runner);	//The thread the HCP65 runs on, CHCP65EmulatorRunner::mcThread.


//The most of the HCP65's time it runs at once (when the host falls behind the HCP65 slows down rather than catching up).
#define HCP65_EMULATOR_MAX_RUN_MS		100
//The HCP65's time run once its programs have finished, before an emulator told to exit then does: the UART's last
//characters leave its FIFO and shift register (10ms is enough at 115200 baud).
#define HCP65_EMULATOR_DONE_MS			100


class CHCP65;
class CHCP65Machine;
class CEmulatorDebugger;


//Runs the HCP65 on a thread of its own, so that it keeps running whatever the window's thread is doing, a dialog shown
//modally over the window included.  It runs to where its clock should be by now, at most HCP65_EMULATOR_MAX_RUN_MS of
//its time at once, and sleeps when that's done.  With a debugger the debugger runs it, and the HCP65's time stands still
//while the debugger has it stopped.
//
//Nothing else touches the HCP65, its boards or the debugger while the thread runs, except between Pause and Resume, when
//it's waiting: Pause returns once it is, and the HCP65's clock starts again from where it was when Resume lets it go.  Pauses
//can nest.  Reset is a pause of its own.  IsFinished says the debugger told the emulator to close, or (SetExitWhenDone)
//the HCP65's programs have all ended (CHCP65DebugPort::HasFinished) and HCP65_EMULATOR_DONE_MS more of its time has
//run, when the thread has stopped and the window should too; GetExitCode is then the start up program's.  Stop stops
//the thread for good, before the HCP65 goes.
//
//SetFast (the emulator's --fast) runs it as fast as the host can, HCP65_EMULATOR_MAX_RUN_MS of its time at once with
//no sleep between, for a test suite: its clock then has nothing to do with the host's (TestBaseLibOnHCP65Plan.txt T7).
//
//SetMachine (Mainboard Full) runs the machine's processors together (CHCP65Machine), the HCP65 being its first, whose
//clock is the machine's.  The debugger still runs the first alone (MultiprocessingPlan.txt D1).
class CHCP65EmulatorRunner
{
protected:
	CHCP65*					mpcHCP65;
	CHCP65Machine*			mpcMachine;			//NULL for one processor.
	CEmulatorDebugger*	mpcDebugger;		//Runs the HCP65 when it's enabled.
	THREAD_ROLE(Runner);
	CNativeThread			mcThread;
	CMutex					mcMutex;
	CConditionVariable		mcChanged;			//Woken when any of the values below changes.
	int						miPauses;			//Pauses not yet resumed.  Under mcMutex, as are the next three.
	bool					mbIdle;				//The thread isn't running the HCP65: it's paused, stopped or not started.
	bool					mbStop;
	bool					mbFinished;
	int64					miStartTime;		//The thread's: GetDebugTickCount when the clock started, -1 to start it again.
	uint64					muiStartCycles;		//The HCP65's cycles then, less those it didn't run when the host fell behind.
	bool					mbExitWhenDone;
	bool					mbFast;
	uint64					muiDoneCycles;		//The thread's: when the HCP65 is done, once its programs have ended; 0 before.
	bool					mbDone;				//Under mcMutex: it was, and miExitCode is the start up program's.
	int						miExitCode;

public:
	void	Init(CHCP65* pcHCP65, CEmulatorDebugger* pcDebugger);
	void	Kill(void);

	bool	Start(void);
	void	Stop(void);

	THREAD_WAITS(Runner);
	void	Pause(void);
	THREAD_RESUMES(Runner);
	void	Resume(void);
	void	Reset(void);
	bool	IsFinished(void);
	void	SetExitWhenDone(bool bExitWhenDone);
	void	SetFast(bool bFast);
	void	SetMachine(CHCP65Machine* pcMachine);
	bool	GetExitCode(int* piExitCode);

protected:
	static void	ThreadFunction(void* pvRunner);
	void		Run(void);
	THREAD_WAITS(Window);
	bool		WaitWhilePaused(void);
	bool		RunDue(void);
	uint64		CyclesDue(int64 iNow);
	bool		IsDone(void);
	void		ReportStackOverflows(void);
	bool		IsStopped(void);
};


#endif // __HCP65_EMULATOR_RUNNER_H__

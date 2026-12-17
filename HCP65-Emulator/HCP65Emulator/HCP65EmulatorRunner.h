#ifndef __HCP65_EMULATOR_RUNNER_H__
#define __HCP65_EMULATOR_RUNNER_H__
#include "EmulatorLib/EmulatorRunner.h"


//The HCP65's time run once its programs have finished, before an emulator told to exit then does: the UART's last
//characters leave its FIFO and shift register (10ms is enough at 115200 baud).
#define HCP65_EMULATOR_DONE_MS			100


class CHCP65;
class CHCP65Machine;


//Runs the HCP65 on a thread of its own (CEmulatorRunner: Pause before touching the HCP65 or its boards, and Resume).
//
//SetExitWhenDone has the thread finish (IsFinished, for the window to stop too) when the HCP65's programs have all ended
//(CHCP65DebugPort::HasFinished) and HCP65_EMULATOR_DONE_MS more of its time has run; GetExitCode is then the start up
//program's.
//
//IsPointerLive is for the window's thread, without a pause: whether the kernal shows its pointer and the HCP65 is running,
//as of the thread's last run, so that the pointer moves with the mouse.
//
//SetMachine (Mainboard Full) runs the machine's processors together (CHCP65Machine), the HCP65 being its first, whose
//clock is the machine's.  The debugger still runs the first alone.
class CHCP65EmulatorRunner : public CEmulatorRunner
{
protected:
	CHCP65*			mpcHCP65;
	CHCP65Machine*	mpcMachine;			//NULL for one processor.
	bool			mbExitWhenDone;
	uint64			muiDoneCycles;		//The thread's: when the HCP65 is done, once its programs have ended; 0 before.
	bool			mbDone;				//Under mcMutex: it was, and miExitCode is the start up program's.
	int				miExitCode;
	bool			mbPointerLive;		//Under mcMutex.

public:
	void	Init(CHCP65* pcHCP65, CEmulatorDebugger* pcDebugger);
	void	Kill(void);

	void	SetExitWhenDone(bool bExitWhenDone);
	void	SetMachine(CHCP65Machine* pcMachine);
	bool	GetExitCode(int* piExitCode);
	bool	IsPointerLive(void);

protected:
	uint64	GetClockRate(void) override;
	uint64	NumTicks(void) override;
	void	RunMachine(uint64 uiCycles) override;
	void	ResetMachine(void) override;
	bool	IsStopped(void) override;
	bool	IsDone(void) override;
	void	ReportStackOverflows(void);
	void	SeePointer(void);
};


#endif // __HCP65_EMULATOR_RUNNER_H__

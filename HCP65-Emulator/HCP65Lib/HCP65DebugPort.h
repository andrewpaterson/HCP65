#ifndef __HCP65_DEBUG_PORT_H__
#define __HCP65_DEBUG_PORT_H__
#include "BaseLib/ArrayTemplate.h"
#include "BaseLib/QueueTemplate.h"
#include "EmulatorDebugLib/DebugTarget.h"
#include "DebugLib/HCP65DebugMessage.h"
#include "HCP65Registers.h"
#include "HCP65PS2Mouse.h"


class CHCP65;


//A process started or ended, as the kernal told the debug port.
struct SHCP65DebugPortEvent
{
	EDebugProcessEvent	eEvent;
	SDebugProcess		sProcess;
};
typedef CQueueTemplate<SHCP65DebugPortEvent>	CQueueHCP65DebugPortEvents;


//A driver the kernal loaded: its file, where it is in MPU RAM and the slot of the first board it drives.  The kernal's
//seldom code is kept as one too, in main memory; it drives no board, so its slot means nothing.
struct SHCP65DebugDriver
{
	uint8	uiSlot;
	uint32	uiAddress;
	uint32	uiSize;
	char	szName[DEBUG_MODULE_NAME_SIZE];
};
typedef CArrayTemplate<SHCP65DebugDriver>	CArrayHCP65DebugDrivers;


//The program a coprocessor was given: the Coprocessor Board's slot, the coprocessor's unit on it and its file, empty
//when it was reset or closed.
struct SHCP65DebugCoprocessor
{
	uint8	uiSlot;
	uint8	uiUnit;
	char	szName[DEBUG_MODULE_NAME_SIZE];
};
typedef CArrayTemplate<SHCP65DebugCoprocessor>	CArrayHCP65DebugCoprocessors;


#define HCP65_STACK_CANARY_SIZE		8		//The kernal's canary below each stack (Kernal/KernalProcess.h's KERNAL_CANARY_SIZE).


//A process's stack went below its canary (HCP65_DEBUG_STACK): where the program was, S then, and the canary.
struct SHCP65StackOverflow
{
	uint8	uiProcess;
	uint32	uiAddress;		//The program address as it wrote: in or just after the writing instruction.
	uint16	uiS;
	uint16	uiCanary;
};


//Where the kernal's slot table is (HCP65_DEBUG_SLOTS): kernel mode addresses of the table and of the running slot's ID,
//its entries and their size, and how one is laid out.
struct SHCP65DebugSlotTable
{
	uint32				uiTable;
	uint32				uiRunning;
	uint16				uiEntrySize;
	uint8				uiEntries;
	SHCP65DebugSlots	sLayout;
};


//What the kernal tells the emulator with WDM (DebugLib/HCP65DebugMessage.h): each process it starts and ends (its ID, its
//program's file and its exit code) for a debugger to follow, and each main memory bank it gives a process (for the
//emulator's fill mode, CHCP65::SetMemoryFill).  It isn't a board: the CHCP65 has one (GetDebugPort) and gives it the
//messages and its resets.  It keeps the processes running, and while they are watched (a debugger is connected) each
//is an event, and a process started stops the HCP65's Run (StopRun) before the process's first instruction so the
//debugger can give it its breakpoints first.  It keeps the drivers the kernal loaded since the last reset, and while
//watched a driver loaded is an event too (TakeDriverEvent) and stops the Run before the driver's code runs, and a reset
//that drops drivers is one (TakeDriversCleared).  A process that failed a check (the kernal's break call) is kept for
//TakeBreak while watched, and stops the Run where the kernal tells of it, before the process ends.  Once a process has
//ended and none is left running (the start up program, and all it ran, are done) it has finished (HasFinished), until
//one starts again; an emulator closes then if it was told to.  It keeps
//the process ID the kernal's copier runs as (HCP65_DEBUG_COPIER, until the next reset), which isn't a process: the
//HCP65 gives it no breakpoints or data watches, and the debug target steps through it whole (IsCopier).  It keeps the
//program each coprocessor was given (HCP65_DEBUG_COPROCESSOR, from COPROC.DRV) until it is reset or closed, or the
//HCP65 is; while watched each is an event (TakeCoprocessorEvent), a program given stopping the Run before it runs,
//and a reset is one for each coprocessor that had a program.  It keeps where the kernal put its seldom code
//(HCP65_DEBUG_SELDOM, OS3.SYS) until the next reset, apart from the drivers; while watched that is an event
//(TakeSeldomEvent) and stops the Run before the code runs, and a reset that drops it is TakeDriversCleared's.  It keeps
//where each process's running stack ends (HCP65_DEBUG_STACK: its canary, as the kernal switches to a thread or moves
//main's), which the HCP65 checks each user mode write against (GetStackCanary): a write with S below the canary, or into
//it, is an overflow (StackOverflow), kept for TakeStackOverflow (the first since it was last taken), and while watched
//a stop like a failed check's, at the instruction.  The kernal itself only finds an overflow at the program's next call,
//by when it may have written over the thread's thread_local data.  It keeps where the kernal's slot table is
//(HCP65_DEBUG_SLOTS, GetSlots) until the next reset, from which the debug target reads the programs' threads.  It
//keeps where the kernal's pointer is and whether it is shown (HCP65_DEBUG_POINTER) until the next reset, and is where
//the emulator's mouse finds it (GetPointerPlace, for CHCP65PS2Mouse::Follow).
class CHCP65DebugPort : public CHCP65PS2PointerPlace
{
protected:
	CHCP65*						mpcHCP65;
	bool						mabRunning[HCP65_NUM_PROCESSES];
	char						maszRunning[HCP65_NUM_PROCESSES][DEBUG_PROCESS_NAME_SIZE];
	bool						mbWatching;
	CQueueHCP65DebugPortEvents	masEvents;
	CArrayHCP65DebugDrivers		masDrivers;
	bool						mbSeldom;			//The kernal put its seldom code at msSeldom.
	SHCP65DebugDriver			msSeldom;
	bool						mbSeldomEvent;
	CQueueTemplate<SHCP65DebugDriver>	masDriverEvents;
	CArrayHCP65DebugCoprocessors		masCoprocessors;	//Those with a program, and its file.
	CQueueTemplate<SHCP65DebugCoprocessor>	masCoprocessorEvents;
	bool						mbDriversCleared;
	bool						mbBreak;			//A process failed a check: muiBreakProcess, at its call muiBreakAddress.
	uint8						muiBreakProcess;
	uint32						muiBreakAddress;
	bool						mbFinished;			//Every process that ran has ended, the last with miFinishedExitCode.
	int							miFinishedExitCode;
	uint8						muiCopierProcess;	//The copier's process ID, 0 if the kernal hasn't told of one.
	uint16						mauiStackCanary[HCP65_NUM_PROCESSES];	//Each process's running stack's canary, 0 if not told.
	bool						mbSlots;			//The kernal told where its slot table is: msSlots.
	SHCP65DebugSlotTable		msSlots;
	uint32						muiPointerPlace;	//Where the kernal keeps its pointer, 0 if it hasn't told,
	bool						mbPointerShown;		//and whether it shows it.
	bool						mbStackOverflow;	//msStackOverflow hasn't been taken.
	SHCP65StackOverflow			msStackOverflow;

public:
	void				Init(CHCP65* pcHCP65);
	void				Kill(void);

	void				Tell(SHCP65DebugMessage* psMessage);
	void				Reset(void);

	size				NumProcesses(void) const;
	bool				GetProcess(size uiIndex, SDebugProcess* psDest);
	void				Watch(bool bWatch);
	bool				TakeEvent(EDebugProcessEvent* peEvent, SDebugProcess* psDest);
	size				NumDrivers(void) const;
	SHCP65DebugDriver*	GetDriver(size uiIndex);
	bool				TakeDriverEvent(SHCP65DebugDriver* psDest);
	bool				TakeDriversCleared(void);
	SHCP65DebugDriver*	GetSeldom(void);
	bool				TakeSeldomEvent(SHCP65DebugDriver* psDest);
	bool				TakeBreak(SDebugProcess* psProcess, uint32* puiAddress);
	bool				HasFinished(int* piExitCode) const;
	bool				IsCopier(uint8 uiProcess) const;
	bool				IsProcessRunning(uint8 uiProcess) const;
	const SHCP65DebugSlotTable*	GetSlots(void) const;
	bool				GetPointerPlace(int* piX, int* piY, uint8* puiTaken) override;
	bool				IsPointerShown(void) const;
	size				NumCoprocessors(void) const;
	SHCP65DebugCoprocessor*	GetCoprocessor(size uiIndex);
	bool				TakeCoprocessorEvent(SHCP65DebugCoprocessor* psDest);
	inline uint16		GetStackCanary(uint8 uiProcess) const { return mauiStackCanary[uiProcess]; }
	void				StackOverflow(uint8 uiProcess, uint32 uiAddress, uint16 uiS);
	bool				TakeStackOverflow(SHCP65StackOverflow* psDest);

protected:
	void				TellProcess(SHCP65DebugMessage* psMessage);
	void				TellDriver(SHCP65DebugMessage* psMessage);
	void				TellCoprocessor(SHCP65DebugMessage* psMessage);
	void				ClearCoprocessors(void);
};


#endif // __HCP65_DEBUG_PORT_H__

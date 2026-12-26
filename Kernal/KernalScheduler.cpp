#include <string.h>
#include <stddef.h>
#include "HCP65DebugMessage.h"
#include "Kernal.h"
#include "KernalDevices.h"
#include "KernalInterrupts.h"
#include "KernalCopier.h"
#include "KernalProcess.h"
#include "KernalProcessors.h"
#include "KernalScheduler.h"
#include "KernalDebug.h"


//What sleeps a process (SKernalProcessEntry's uiWake).
#define KERNAL_WAKE_INTERRUPT		0x01		//An interrupt handled or a tick.
#define KERNAL_WAKE_EVENT			0x02		//KernalEvent.
#define KERNAL_WAKE_DEADLINE		0x04		//uiDeadline ticks after uiWakeTicks.
#define KERNAL_WAKE_ADDRESS			0x08		//KernalWakeAddress on uiWaitAddress, which it clears.

#define KERNAL_KERNAL_INDEX			KERNAL_NUM_PROCESS_PAGES	//The kernal's main's entry, after the pages'.
#define KERNAL_NUM_ENTRIES			(KERNAL_NUM_PROCESS_PAGES + 1)
#define KERNAL_NO_PROCESS			0xFF		//Not a process here (process $FF is, in a process ID).

//The frame KernalSwitch pulls from a new process's kernal stack: D (2), B, P, then RTL's address less one (3).
#define KERNAL_NEW_FRAME_SIZE		7
#define KERNAL_NEW_STATUS			0x04		//16 bit registers, interrupts disabled.

//A thread's stack: its room in its program's bank 0, from KERNAL_USER_STACK_CANARY up, first fit, a multiple of 256
//bytes; the program's main stack keeps $EFFF down to above the highest room, and a room is made only if the main stack
//keeps KERNAL_THREAD_MAIN_ROOM bytes below where it is now.
#define KERNAL_THREAD_MIN_STACK		0x100
#define KERNAL_THREAD_MAX_STACK		0xE000
#define KERNAL_THREAD_MAIN_ROOM		0x400

static const uint8	gauiKernalStackCanary[KERNAL_CANARY_SIZE] = { 0x5A, 0xA5, 0x3C, 0xC3, 0x69, 0x96, 0xF0, 0x0F };


//A gate (KernalTakeGates): who has it and how many times, and the first process to sleep for it, which has it next.
struct SKernalGate
{
	uint8	uiHolder;
	uint8	uiDepth;
	uint8	uiWaiter;			//KERNAL_GATE_NO_WAITER: none (the kernal's main, which never waits its turn).
};


//A slot: a schedulable context, with its kernal stack.  A program's main slot is the one its ID names, and keeps what is
//the program's: its parent, KERNAL_PROCESS_BACKGROUND, _SHARE and _ORPHAN, and its result and exit code once it has
//ended.  Every slot of a program has uiProgram, the main slot's ID, whose remap page the switch loads; until threads
//(Part B2) a program has only its main slot.
struct SKernalProcessEntry
{
	SKernalCallState	sState;				//Its call's state while another runs.
	uint32				uiWakeInterrupts;	//guiKernalInterrupts when it went to sleep.
	uint32				uiWakeTicks;		//guiKernalTicks then.
	uint32				uiWakeEvents;		//guiKernalEvents then.
	uint32				uiDeadline;			//Ticks from uiWakeTicks, with KERNAL_WAKE_DEADLINE.
	uint32				uiWaitAddress;		//The word it waits on with KERNAL_WAKE_ADDRESS (KernalWaitOnAddress), 0 once woken.
	uint16				uiS;				//Its kernal stack pointer while another runs.
	uint16				uiResult;			//KERNAL_PROCESS_EXITED or why it ended, once ended.
	uint16				uiExitCode;
	uint8				uiState;			//KERNAL_PROCESS_STATE_FREE, _RUNNABLE, _SLEEPING, _ENDED.
	uint8				uiFlags;			//KERNAL_PROCESS_BACKGROUND, _SHARE, _END_ASKED.
	uint8				uiParent;			//The program that ran or started it, KERNAL_KERNAL_CONTEXT for the kernal.
	uint8				uiWake;				//KERNAL_WAKE_* while it sleeps.
	uint8				uiProgram;			//Its program's main slot (its own ID for a program's main slot).
	uint32				uiThreadResult;		//A thread's result (KernalEndThread), once it has ended.
	uint16				uiRoomBottom;		//A thread's stack room in its program's bank 0, its canary at the bottom
	uint16				uiRoomSize;			//(KernalFindRoom); no room for a program's main slot.
};


uint16								guiKernalSwitchFrom;
uint16								guiKernalSwitchTo;
uint16								guiKernalFileStackFrom;
static void							(*gfKernalFileJob)(void);
static bool							gbKernalOnFileStack;
static const char*					gszKernalLoadPath;		//KernalLoadJob's arguments and result.
static const char*					gszKernalLoadArguments;
static const uint8*					gpuiKernalLoadBytes;
static uint32						guiKernalLoadSize;
static uint8						guiKernalLoadProcess;
static SKernalCallState*			gpsKernalLoadState;
static uint16						guiKernalLoadResult;
uint16								guiKernalSliceStart;
static bool							gbKernalHeld;			//The running process has had I set at every look since guiKernalHeldSince (T5).
static uint16						guiKernalHeldSince;		//The tick's low word when it was first seen with I set.
static SKernalProcessEntry			gasKernalProcesses[KERNAL_NUM_ENTRIES];
static SKernalProcessEntry*			gpsKernalPrevious;		//The entry KernalSwitch left, whose uiS the one it entered keeps.
static volatile uint32				guiKernalEvents;
static uint8						guiKernalRunning;		//The process running, KERNAL_KERNAL_CONTEXT for the kernal's main.
static uint16						guiKernalForeground;	//MPU0's: the program with the console's foreground (KernalForegroundID).
static uint16						gauiKernalForegroundTo[KERNAL_MAX_PROCESSORS * KERNAL_NUM_PROCESS_PAGES];	//MPU0: who has
																	//the foreground back when each process ends with it (KernalForegroundIndex).
static bool							gbKernalSchedulerRunning;
static void							(*gfKernalForwardMain)(void);	//KernalForwardMain, set by late code (KernalStartForwarding), so that
																	//the calls it runs stay late code.
uint8								guiKernalForwardPage = KERNAL_FORWARD_CONTEXT;	//The page of the call the forwarding context runs,
uint16								guiKernalForwardCaller;	//and its caller (KernalCallerID): KernalRunForwardedCall's,
uint8								guiKernalForwardFlags;	//and its process's KERNAL_PROCESS_* flags (KernalCallerFlags).
static SKernalGate					gasKernalGates[KERNAL_NUM_GATES];


//////////////////////////////////////////////////////////////////////////
//
// The table's entry for uiProcess (a process ID, or the kernal's main).
//
//////////////////////////////////////////////////////////////////////////
static SKernalProcessEntry* KernalEntry(uint8 uiProcess)
{
	if (uiProcess == KERNAL_KERNAL_CONTEXT)
	{
		return &gasKernalProcesses[KERNAL_KERNAL_INDEX];
	}
	return &gasKernalProcesses[uiProcess - KERNAL_PROCESS_BASE_ID];
}


//////////////////////////////////////////////////////////////////////////
//
// The process (or kernal) ID of table entry uiIndex.
//
//////////////////////////////////////////////////////////////////////////
static uint8 KernalEntryID(uint8 uiIndex)
{
	return (uiIndex == KERNAL_KERNAL_INDEX) ? KERNAL_KERNAL_CONTEXT : (uint8)(KERNAL_PROCESS_BASE_ID + uiIndex);
}


//////////////////////////////////////////////////////////////////////////
//
// The program the slot uiSlot runs (its main slot's ID): itself for the
// kernal's main and the forwarding context, which aren't programs.
//
//////////////////////////////////////////////////////////////////////////
static uint8 KernalSlotProgram(uint8 uiSlot)
{
	if ((uiSlot == KERNAL_KERNAL_CONTEXT) || (uiSlot == KERNAL_FORWARD_CONTEXT))
	{
		return uiSlot;
	}
	return KernalEntry(uiSlot)->uiProgram;
}


//////////////////////////////////////////////////////////////////////////
//
// The program the running slot runs (KernalSlotProgram): the owner of
// what it makes, where KernalCallerID is also the processor's.
//
//////////////////////////////////////////////////////////////////////////
static uint8 KernalRunningProgram(void)
{
	return KernalSlotProgram(guiKernalRunning);
}


//////////////////////////////////////////////////////////////////////////
//
// Who the running call is for: the processor above
// KERNAL_DEVICE_PROCESSOR_SHIFT and the process, the other processor's
// process whose call the forwarding context runs (C6).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE uint16 KernalCallerID(void)
{
	if (guiKernalRunning == KERNAL_FORWARD_CONTEXT)
	{
		return guiKernalForwardCaller;
	}
	return (uint16)(((uint16)KernalProcessorNumber() << KERNAL_DEVICE_PROCESSOR_SHIFT) | KernalCurrentProcess());
}


//////////////////////////////////////////////////////////////////////////
//
// The running call is for another processor's process (KernalCallerID).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE bool KernalIsCallerRemote(void)
{
	return (KernalCallerID() >> KERNAL_DEVICE_PROCESSOR_SHIFT) != KernalProcessorNumber();
}


//////////////////////////////////////////////////////////////////////////
//
// The byte a board's unit, its handles, the picture and its images keep
// for uiCaller (KernalCallerID) as their owner: this processor's
// process's ID ($F2 to $FF), or for another's the processor's number + 1
// above its ID's low four bits ($12 to $3F).  Only the first is a
// process here, with a page (KernalIsProcessID).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE uint8 KernalCallerOwner(uint16 uiCaller)
{
	uint8	uiProcessor;

	uiProcessor = (uint8)(uiCaller >> KERNAL_DEVICE_PROCESSOR_SHIFT);
	if (uiProcessor == KernalProcessorNumber())
	{
		return (uint8)uiCaller;
	}
	return (uint8)(((uiProcessor + 1) << 4) | (uiCaller & 0x0F));
}


//////////////////////////////////////////////////////////////////////////
//
// uiOwner is another processor's process (KernalCallerOwner).
//
//////////////////////////////////////////////////////////////////////////
bool KernalIsRemoteOwner(uint8 uiOwner)
{
	return (uiOwner >= 0x10) && (uiOwner < (uint8)((KERNAL_MAX_PROCESSORS + 1) << 4));
}


//////////////////////////////////////////////////////////////////////////
//
// The KERNAL_PROCESS_* flags of the process the running call is for
// (KernalCallerID): the forwarded caller's in the forwarding context
// (C12: whether it shares the console).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE uint8 KernalCallerFlags(void)
{
	if (guiKernalRunning == KERNAL_FORWARD_CONTEXT)
	{
		return guiKernalForwardFlags;
	}
	return KernalProcessFlags(KernalCurrentProcess());
}


//////////////////////////////////////////////////////////////////////////
//
// How busy this processor is, for placement (C10, Q27): 2 for each
// process that can run, 1 for each that sleeps.
//
//////////////////////////////////////////////////////////////////////////
uint8 KernalLoad(void)
{
	SKernalProcessEntry*	psEntry;
	uint8					uiLoad;
	uint8					i;

	uiLoad = 0;
	for (i = 0; i < KERNAL_NUM_ENTRIES; i++)
	{
		psEntry = &gasKernalProcesses[i];
		if (KernalIsProcessID(KernalEntryID(i)))
		{
			if (psEntry->uiState == KERNAL_PROCESS_STATE_RUNNABLE)
			{
				uiLoad = (uint8)(uiLoad + 2);
			}
			else if (psEntry->uiState == KERNAL_PROCESS_STATE_SLEEPING)
			{
				uiLoad++;
			}
		}
	}
	return uiLoad;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the running entry may sleep for a forwarded call's answer: a
// process, or the forwarding context passing a call on.
//
//////////////////////////////////////////////////////////////////////////
bool KernalCanSleepForCall(void)
{
	return gbKernalSchedulerRunning && (KernalIsProcessID(guiKernalRunning) || (guiKernalRunning == KERNAL_FORWARD_CONTEXT));
}


bool KernalIsProcessID(uint8 uiProcess)
{
	return (uiProcess >= KERNAL_PROCESS_BASE_ID + 2) && (uiProcess != KERNAL_COPIER_PROCESS_ID);
}


KERNAL_NO_INLINE static void KernalForegroundToChild(uint8 uiProcess);


//////////////////////////////////////////////////////////////////////////
//
// Whether table entry psEntry is a slot that hasn't ended: a program's
// main slot that has ended while its threads run has.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalIsSlotLive(SKernalProcessEntry* psEntry)
{
	return (psEntry->uiState == KERNAL_PROCESS_STATE_RUNNABLE) || (psEntry->uiState == KERNAL_PROCESS_STATE_SLEEPING);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether uiProcess is a program that hasn't ended (not a thread's slot).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE bool KernalIsLive(uint8 uiProcess)
{
	SKernalProcessEntry*	psEntry;

	if (!KernalIsProcessID(uiProcess))
	{
		return false;
	}
	psEntry = KernalEntry(uiProcess);
	return (psEntry->uiProgram == uiProcess) && (KernalIsSlotLive(psEntry) || (psEntry->uiState == KERNAL_PROCESS_STATE_EXITING));
}


//////////////////////////////////////////////////////////////////////////
//
// The bottom of table entry uiIndex's kernal stack, where its canary is
// (KERNAL_PROCESS_STACKS_TOP: the processes' are counted down from $FF's,
// skipping the copier's ID).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint8* KernalStackBottom(uint8 uiIndex)
{
	uint8	uiProcess;
	uint8	uiBelow;

	if (uiIndex == KERNAL_KERNAL_INDEX)
	{
		return (uint8*)(KERNAL_STACK_TOP + 1 - KERNAL_MAIN_STACK_SIZE);
	}
	if (uiIndex == KERNAL_FORWARD_CONTEXT - KERNAL_PROCESS_BASE_ID)
	{
		return (uint8*)KERNAL_FORWARD_STACK_BOTTOM;
	}
	uiProcess = KernalEntryID(uiIndex);
	uiBelow = (uint8)(KERNAL_FIRST_PROCESS_ID - uiProcess);
	if (uiProcess < KERNAL_COPIER_PROCESS_ID)
	{
		uiBelow--;
	}
	return (uint8*)(KERNAL_PROCESS_STACKS_TOP + 1 - (uint32)(uiBelow + 1) * KERNAL_PROCESS_STACK_SIZE);
}


//////////////////////////////////////////////////////////////////////////
//
// Tells the debug port where the slot table is and how a slot is laid out,
// so a debugger can show the programs' threads.  Once, as the late code
// starts (KernalLate).  A seldom entry: OS.SYS and the late code have no
// room for it.
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE void KernalDebugSlotTable(void)
{
	static const SHCP65DebugSlots	sLayout =
	{
		KERNAL_PROCESS_BASE_ID,
		KERNAL_KERNAL_INDEX,
		(uint8)(offsetof(SKernalProcessEntry, sState) + offsetof(SKernalCallState, sCall)),
		(uint8)offsetof(SKernalProcessEntry, uiState),
		(uint8)offsetof(SKernalProcessEntry, uiProgram),
		(uint8)offsetof(SKernalProcessEntry, uiRoomBottom),
		(uint8)offsetof(SKernalProcessEntry, uiRoomSize),
		KERNAL_PROCESS_STATE_FREE,
		KERNAL_PROCESS_STATE_RUNNABLE,
		KERNAL_PROCESS_STATE_SLEEPING,
		KERNAL_PROCESS_STATE_ENDED,
		KERNAL_PROCESS_STATE_EXITING
	};

	KernalDebugSlots(gasKernalProcesses, KERNAL_NUM_ENTRIES, (uint16)sizeof(SKernalProcessEntry), &guiKernalRunning, &sLayout);
}


//////////////////////////////////////////////////////////////////////////
//
// Starts the scheduler: the kernal's main is the context running, and
// every kernal stack gets its canary.
//
//////////////////////////////////////////////////////////////////////////
void KernalInitScheduler(void)
{
	uint8	i;

	memset(gasKernalProcesses, 0, sizeof(gasKernalProcesses));
	for (i = 0; i < KERNAL_NUM_ENTRIES; i++)
	{
		if ((i == KERNAL_KERNAL_INDEX) || KernalIsProcessID(KernalEntryID(i)))
		{
			memcpy(KernalStackBottom(i), gauiKernalStackCanary, KERNAL_CANARY_SIZE);
		}
		gasKernalProcesses[i].uiParent = KERNAL_KERNAL_CONTEXT;
		gasKernalProcesses[i].uiProgram = KernalEntryID(i);
	}
	gasKernalProcesses[KERNAL_KERNAL_INDEX].uiState = KERNAL_PROCESS_STATE_RUNNABLE;
	memcpy((uint8*)KERNAL_FILE_STACK_BOTTOM, gauiKernalStackCanary, KERNAL_CANARY_SIZE);
	gbKernalOnFileStack = false;
	memset(gasKernalGates, 0, sizeof(gasKernalGates));
	guiKernalRunning = KERNAL_KERNAL_CONTEXT;
	guiKernalForeground = KERNAL_KERNAL_CONTEXT;
	guiKernalSliceStart = (uint16)guiKernalTicks;
	gbKernalHeld = false;
	gbKernalSchedulerRunning = true;
}


//////////////////////////////////////////////////////////////////////////
//
// KernalSwitch's frame at puiStack, so that it "returns" to
// KernalProcessEntry: D, B (the entry's bank), P, the entry less one.
//
//////////////////////////////////////////////////////////////////////////
static void KernalWriteNewFrame(uint8* puiStack)
{
	uint32	uiEntry;

	uiEntry = (uint32)&KernalProcessEntry - 1;
	puiStack[0] = 0;
	puiStack[1] = 0;
	puiStack[2] = (uint8)(uiEntry >> 16);
	puiStack[3] = KERNAL_NEW_STATUS;
	puiStack[4] = (uint8)uiEntry;
	puiStack[5] = (uint8)(uiEntry >> 8);
	puiStack[6] = (uint8)(uiEntry >> 16);
}


//////////////////////////////////////////////////////////////////////////
//
// Mainboard Full (Q25): starts the forwarding context, which runs the
// calls other processors send this one (KernalForwardMain), one at a
// time, on a kernal stack of its own (KERNAL_FORWARD_STACK_BOTTOM), so a
// call may sleep.  Once the scheduler has started; again does nothing.
//
//////////////////////////////////////////////////////////////////////////
void KernalStartForwarding(void)
{
	SKernalProcessEntry*	psEntry;
	uint8*					puiStack;

	psEntry = KernalEntry(KERNAL_FORWARD_CONTEXT);
	if (psEntry->uiState != KERNAL_PROCESS_STATE_FREE)
	{
		return;
	}
	gfKernalForwardMain = KernalForwardMain;
	memcpy((uint8*)KERNAL_FORWARD_STACK_BOTTOM, gauiKernalStackCanary, KERNAL_CANARY_SIZE);
	puiStack = (uint8*)(KERNAL_FORWARD_STACK_BOTTOM + KERNAL_FORWARD_STACK_SIZE - KERNAL_NEW_FRAME_SIZE);
	KernalWriteNewFrame(puiStack);
	memset(psEntry, 0, sizeof(SKernalProcessEntry));
	psEntry->uiS = (uint16)((uint32)puiStack - 1);
	psEntry->uiParent = KERNAL_KERNAL_CONTEXT;
	psEntry->uiProgram = KERNAL_FORWARD_CONTEXT;
	psEntry->uiFlags = KERNAL_PROCESS_BACKGROUND;
	psEntry->uiState = KERNAL_PROCESS_STATE_RUNNABLE;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool KernalIsSchedulerRunning(void)
{
	return gbKernalSchedulerRunning;
}


//////////////////////////////////////////////////////////////////////////
//
// A kernal stack has grown past its room: nothing can be trusted now.
// The status says so and the processor stops taking anything.
//
//////////////////////////////////////////////////////////////////////////
static void KernalStackOverflowed(uint8 uiProcess)
{
	KernalInterruptsOff();
	gsKernalStatus.uiState = KERNAL_STATE_KERNAL_STACK;
	gsKernalStatus.uiBootResult = uiProcess;
	for (;;)
	{
		KernalWaitForInterrupt();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether table entry psEntry can run now.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalIsReady(SKernalProcessEntry* psEntry)
{
	if (psEntry->uiState == KERNAL_PROCESS_STATE_RUNNABLE)
	{
		return true;
	}
	if (psEntry->uiState != KERNAL_PROCESS_STATE_SLEEPING)
	{
		return false;
	}
	if (psEntry->uiFlags & KERNAL_PROCESS_END_ASKED)
	{
		return true;
	}
	if ((psEntry->uiWake & KERNAL_WAKE_INTERRUPT) &&
		((psEntry->uiWakeInterrupts != guiKernalInterrupts) || (psEntry->uiWakeTicks != guiKernalTicks)))
	{
		return true;
	}
	//MPU0's signal is an NMI, not counted: a satellite's main reads its messages as soon as one comes.  (MPU0 serves
	//its own in KernalSchedule, where a sleeper that only looked again would keep it from them.)
	if (gbKernalSignalled && (psEntry->uiWake & KERNAL_WAKE_INTERRUPT) && (psEntry == &gasKernalProcesses[KERNAL_KERNAL_INDEX]) && (KernalProcessorNumber() != 0))
	{
		return true;
	}
	if ((psEntry->uiWake & KERNAL_WAKE_EVENT) && (psEntry->uiWakeEvents != guiKernalEvents))
	{
		return true;
	}
	if ((psEntry->uiWake & KERNAL_WAKE_DEADLINE) && (guiKernalTicks - psEntry->uiWakeTicks >= psEntry->uiDeadline))
	{
		return true;
	}
	if ((psEntry->uiWake & KERNAL_WAKE_ADDRESS) && (psEntry->uiWaitAddress == 0))
	{
		return true;
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The next entry that can run after the running one, round the table,
// the running one last; KERNAL_NUM_ENTRIES if none can.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint8 KernalPickNext(void)
{
	uint8	uiRunning;
	uint8	uiIndex;
	uint8	i;

	uiRunning = (guiKernalRunning == KERNAL_KERNAL_CONTEXT) ? KERNAL_KERNAL_INDEX : (uint8)(guiKernalRunning - KERNAL_PROCESS_BASE_ID);
	for (i = 1; i <= KERNAL_NUM_ENTRIES; i++)
	{
		uiIndex = (uint8)(uiRunning + i);
		if (uiIndex >= KERNAL_NUM_ENTRIES)
		{
			uiIndex = (uint8)(uiIndex - KERNAL_NUM_ENTRIES);
		}
		if (KernalIsReady(&gasKernalProcesses[uiIndex]))
		{
			return uiIndex;
		}
	}
	return KERNAL_NUM_ENTRIES;
}


//////////////////////////////////////////////////////////////////////////
//
// Leaves the running process for table entry uiIndex, which then runs:
// returns when something switches back to this one.
//
//////////////////////////////////////////////////////////////////////////
static void KernalSwitchTo(uint8 uiIndex)
{
	SKernalProcessEntry*	psFrom;
	SKernalProcessEntry*	psTo;
	uint8					uiTo;

	uiTo = KernalEntryID(uiIndex);
	psFrom = KernalEntry(guiKernalRunning);
	psTo = &gasKernalProcesses[uiIndex];
	if (memcmp(KernalStackBottom((guiKernalRunning == KERNAL_KERNAL_CONTEXT) ? KERNAL_KERNAL_INDEX : (uint8)(guiKernalRunning - KERNAL_PROCESS_BASE_ID)),
			   gauiKernalStackCanary, KERNAL_CANARY_SIZE) != 0)
	{
		KernalStackOverflowed(guiKernalRunning);
	}

	KernalSaveCallState(&psFrom->sState);
	KernalLoadCallState(&psTo->sState, (uiTo == KERNAL_FORWARD_CONTEXT) ? guiKernalForwardPage : KernalSlotProgram(uiTo));
	psTo->uiState = KERNAL_PROCESS_STATE_RUNNABLE;
	gpsKernalPrevious = psFrom;
	guiKernalRunning = uiTo;
	guiKernalSwitchTo = psTo->uiS;
	guiKernalSliceStart = (uint16)guiKernalTicks;
	gbKernalHeld = false;
	KernalSwitch();

	//Back in this process, switched to by another: it keeps where it left its stack.
	gpsKernalPrevious->uiS = guiKernalSwitchFrom;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs whatever can run, the running process included once it can: waits
// for an interrupt while nothing can, serving the satellites' messages on
// Mainboard Full, and looks again at once if one of those was an event.
// The running process's state says what it waits for.  A pending IRQ is
// taken before each look, as it would be in the wait: switch after switch
// with none taken kept a UART's for over a millisecond.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalSchedule(void)
{
	SKernalProcessEntry*	psRunning;
	uint32					uiEvents;
	uint8					uiIndex;

	psRunning = KernalEntry(guiKernalRunning);
	for (;;)
	{
		KernalTakeInterrupts();
		uiEvents = guiKernalEvents;
		uiIndex = KernalPickNext();
		if (uiIndex < KERNAL_NUM_ENTRIES)
		{
			if (&gasKernalProcesses[uiIndex] == psRunning)
			{
				psRunning->uiState = KERNAL_PROCESS_STATE_RUNNABLE;
				return;
			}
			KernalSwitchTo(uiIndex);
			return;
		}
		if (gfKernalServeMessages)
		{
			gfKernalServeMessages();
		}
		//A satellite's signal is an NMI, so it may have come since KernalPickNext passed its main context over.
		if ((uiEvents == guiKernalEvents) && !KernalIsReady(&gasKernalProcesses[KERNAL_KERNAL_INDEX]))
		{
			KernalWaitForInterrupt();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Runs fJob on the file stack (KERNAL_FILE_STACK_TOP), one stack all the
// processes' calls share for work that never sleeps: the file system's
// and the loader's, the deepest the kernal does, so the processes' own
// kernal stacks need room only for the calls that sleep.  A job that
// sleeps halts the kernal (KERNAL_STATE_FILE_STACK_SLEEP).  Already on it,
// fJob just runs.
//
//////////////////////////////////////////////////////////////////////////
void KernalOnFileStack(void (*fJob)(void))
{
	if (gbKernalOnFileStack)
	{
		fJob();
		return;
	}
	gfKernalFileJob = fJob;
	gbKernalOnFileStack = true;
	KernalRunOnFileStack();
	gbKernalOnFileStack = false;
	if (memcmp((uint8*)KERNAL_FILE_STACK_BOTTOM, gauiKernalStackCanary, KERNAL_CANARY_SIZE) != 0)
	{
		KernalStackOverflowed(KERNAL_FILE_STACK_OWNER);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// KernalOnFileStack's job, on the file stack (Start.asm's
// KernalRunOnFileStack calls it).
//
//////////////////////////////////////////////////////////////////////////
extern "C" void KernalFileStackMain(void)
{
	gfKernalFileJob();
}


//////////////////////////////////////////////////////////////////////////
//
// KernalLoadProcess on the file stack, for KernalCreateProcess.
//
//////////////////////////////////////////////////////////////////////////
static void KernalLoadJob(void)
{
	guiKernalLoadResult = KernalLoadProcess(gszKernalLoadPath, gpuiKernalLoadBytes, guiKernalLoadSize, gszKernalLoadArguments, guiKernalLoadProcess, gpsKernalLoadState);
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps the running process (or the kernal's main) for uiWake.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalSleepFor(uint8 uiWake, uint32 uiDeadline)
{
	SKernalProcessEntry*	psRunning;

	//Another process's call would use the file stack under this one's (KernalOnFileStack).
	if (gbKernalOnFileStack)
	{
		KernalInterruptsOff();
		gsKernalStatus.uiState = KERNAL_STATE_FILE_STACK_SLEEP;
		gsKernalStatus.uiBootResult = guiKernalRunning;
		for (;;)
		{
			KernalWaitForInterrupt();
		}
	}

	psRunning = KernalEntry(guiKernalRunning);
	psRunning->uiState = KERNAL_PROCESS_STATE_SLEEPING;
	psRunning->uiWake = uiWake;
	psRunning->uiWakeInterrupts = guiKernalInterrupts;
	psRunning->uiWakeTicks = guiKernalTicks;
	psRunning->uiWakeEvents = guiKernalEvents;
	psRunning->uiDeadline = uiDeadline;
	KernalSchedule();
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps until an interrupt is handled or the timer ticks: what
// KernalWaitForInterrupt was in a wait's loop, which then looks again.
//
//////////////////////////////////////////////////////////////////////////
void KernalSleepForInterrupt(void)
{
	if (!gbKernalSchedulerRunning)
	{
		KernalWaitForInterrupt();
		return;
	}
	KernalSleepFor(KERNAL_WAKE_INTERRUPT, 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps until a kernal event (KernalEvent), or the process is asked to
// end.
//
//////////////////////////////////////////////////////////////////////////
void KernalSleepForEvent(void)
{
	if (!gbKernalSchedulerRunning)
	{
		KernalWaitForInterrupt();
		return;
	}
	KernalSleepFor(KERNAL_WAKE_EVENT, 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps until a kernal event (KernalEvent), for up to uiTicks of the
// timer, or until the process is asked to end.
//
//////////////////////////////////////////////////////////////////////////
void KernalSleepForEventOrTicks(uint32 uiTicks)
{
	if (!gbKernalSchedulerRunning)
	{
		KernalWaitForInterrupt();
		return;
	}
	KernalSleepFor(KERNAL_WAKE_EVENT | KERNAL_WAKE_DEADLINE, uiTicks);
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps for uiTicks of the timer.  False if the process was asked to end
// first.
//
//////////////////////////////////////////////////////////////////////////
bool KernalSleepTicks(uint32 uiTicks)
{
	uint32	uiStart;

	uiStart = guiKernalTicks;
	while (guiKernalTicks - uiStart < uiTicks)
	{
		if (KernalIsEndAsked())
		{
			return false;
		}
		if (!gbKernalSchedulerRunning)
		{
			KernalWaitForInterrupt();
			continue;
		}
		KernalSleepFor(KERNAL_WAKE_DEADLINE, uiTicks - (guiKernalTicks - uiStart));
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Something a sleeper for events may be waiting for has happened.
//
//////////////////////////////////////////////////////////////////////////
void KernalEvent(void)
{
	guiKernalEvents++;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the running process has been asked to end: its waits give up.
//
//////////////////////////////////////////////////////////////////////////
bool KernalIsEndAsked(void)
{
	if (guiKernalRunning == KERNAL_KERNAL_CONTEXT)
	{
		return false;
	}
	return (KernalEntry(guiKernalRunning)->uiFlags & KERNAL_PROCESS_END_ASKED) != 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the running process's code had I set, and has at every look
// since it was first seen so for less than a whole turn: the ticks are
// counted from that look, not from the turn's start, so a process whose
// turn ran on in a kernal call is held too.  A look, or a kernal call
// (KernalCallSeen), that finds I clear starts the count again.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalIsHeld(void)
{
	if (!KernalUserInterruptsOff())
	{
		gbKernalHeld = false;
		return false;
	}
	if (!gbKernalHeld)
	{
		gbKernalHeld = true;
		guiKernalHeldSince = (uint16)guiKernalTicks;
	}
	return (uint16)((uint16)guiKernalTicks - guiKernalHeldSince) < KERNAL_SLICE_TICKS;
}


//////////////////////////////////////////////////////////////////////////
//
// A kernal call from the running process (KernalCopCall): one made with I
// clear ends the stretch with I set that KernalIsHeld counts from, though
// no tick looked while I was clear (a turn mostly spent in calls, a
// Codabase commit's file writes, is seldom looked at in user mode).
//
//////////////////////////////////////////////////////////////////////////
void KernalCallSeen(bool bInterruptsOff)
{
	if (!bInterruptsOff)
	{
		gbKernalHeld = false;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// From Start.asm's NMI handler (when the running process's turn is over)
// and IRQ handler, with the processor in user mode: switches to another
// process if the turn is over, or an interrupt has woken the foreground
// process; but not, until a whole turn more is over from the first look
// that found it, from code that had I set (KernalIsHeld: atomic against its program's
// other threads, as Libc65's <atomic>
// is, yet unable to stop the machine's other programs for longer).  Never
// while the copier runs.  First, on Mainboard Full, MPU0
// serves what the satellites sent (KernalServeMessages).  A process that has read or
// written a bank it hasn't (KernalTakeBadAccess), or been asked
// to end, ends instead of going back to user mode (gsKernalCall.uiExit).
//
//////////////////////////////////////////////////////////////////////////
extern "C" void KernalPreemptCheck(void)
{
	SKernalProcessEntry*	psRunning;
	SKernalProcessEntry*	psForeground;
	uint8					uiIndex;
	uint8					uiBoost;
	uint16					uiTurn;
	bool					bHeld;
	bool					bBadAccess;

	bBadAccess = KernalTakeBadAccess();		//First, while the process that made it is the one running.
	if (gbKernalSignalled && gfKernalServeMessages && !gbKernalCopierRunning)
	{
		gfKernalServeMessages();
	}
	if (!gbKernalSchedulerRunning || (guiKernalRunning == KERNAL_KERNAL_CONTEXT) || gbKernalCopierRunning)
	{
		return;
	}
	if (bBadAccess)
	{
		gsKernalCall.uiExit = KERNAL_PROCESS_BAD_ACCESS;
		gsKernalCall.uiExitCode = 0;
		return;
	}
	psRunning = KernalEntry(guiKernalRunning);
	uiTurn = (uint16)((uint16)guiKernalTicks - guiKernalSliceStart);
	bHeld = KernalIsHeld();
	uiBoost = KERNAL_NUM_ENTRIES;
	if (!bHeld && (guiKernalForeground != KernalRunningProgram()) && (guiKernalForeground <= 0xFF) && KernalIsLive((uint8)guiKernalForeground))
	{
		//The foreground program's slot an interrupt has woken: it or one of its threads'.
		for (uiIndex = 0; uiIndex < KERNAL_NUM_PROCESS_PAGES; uiIndex++)
		{
			psForeground = &gasKernalProcesses[uiIndex];
			if ((psForeground->uiProgram == (uint8)guiKernalForeground) && (psForeground->uiState == KERNAL_PROCESS_STATE_SLEEPING) &&
				(psForeground->uiWake & KERNAL_WAKE_INTERRUPT) && (psForeground->uiWakeInterrupts != guiKernalInterrupts))
			{
				uiBoost = uiIndex;
				break;
			}
		}
	}
	if (uiBoost < KERNAL_NUM_ENTRIES)
	{
		psRunning->uiState = KERNAL_PROCESS_STATE_RUNNABLE;
		KernalSwitchTo(uiBoost);
	}
	else if (!bHeld && (uiTurn >= KERNAL_SLICE_TICKS))
	{
		uiIndex = KernalPickNext();
		if ((uiIndex < KERNAL_NUM_ENTRIES) && (&gasKernalProcesses[uiIndex] != psRunning))
		{
			psRunning->uiState = KERNAL_PROCESS_STATE_RUNNABLE;
			KernalSwitchTo(uiIndex);
		}
		else
		{
			guiKernalSliceStart = (uint16)guiKernalTicks;
		}
	}

	if (KernalIsEndAsked())
	{
		gsKernalCall.uiExit = KERNAL_PROCESS_EXITED;
		gsKernalCall.uiExitCode = KERNAL_ENDED_EXIT_CODE;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the running slot is the last of its program's that hasn't
// ended: the program ends with it.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalIsLastSlot(void)
{
	SKernalProcessEntry*	psEntry;
	uint8					uiProgram;
	uint8					i;

	uiProgram = KernalRunningProgram();
	for (i = 0; i < KERNAL_NUM_PROCESS_PAGES; i++)
	{
		psEntry = &gasKernalProcesses[i];
		if ((KernalEntryID(i) != guiKernalRunning) && (psEntry->uiProgram == uiProgram) && KernalIsSlotLive(psEntry))
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Asks every slot of the program uiProcess but uiExcept (a slot's ID, or
// KERNAL_KERNAL_CONTEXT for none) to end (T3): each ends at its next way
// back to user mode, and its waits give up.
//
//////////////////////////////////////////////////////////////////////////
static void KernalAskProgramToEnd(uint8 uiProcess, uint8 uiExcept)
{
	uint8	i;

	for (i = 0; i < KERNAL_NUM_PROCESS_PAGES; i++)
	{
		if ((gasKernalProcesses[i].uiState != KERNAL_PROCESS_STATE_FREE) && (gasKernalProcesses[i].uiProgram == uiProcess) &&
			(KernalEntryID(i) != uiExcept))
		{
			gasKernalProcesses[i].uiFlags |= KERNAL_PROCESS_END_ASKED;
		}
	}
	KernalEvent();
}


//////////////////////////////////////////////////////////////////////////
//
// Whether table entry psEntry is a slot of uiProgram's with a stack room
// (a thread's that hasn't been freed).
//
//////////////////////////////////////////////////////////////////////////
static bool KernalHasRoom(SKernalProcessEntry* psEntry, uint8 uiProgram)
{
	return (psEntry->uiState != KERNAL_PROCESS_STATE_FREE) && (psEntry->uiProgram == uiProgram) && (psEntry->uiRoomSize != 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Puts uiProgram's main stack's canary above the highest of its threads'
// stack rooms (T1), at KERNAL_USER_STACK_CANARY when it has none.  Not
// once its main slot has ended.
//
//////////////////////////////////////////////////////////////////////////
static void KernalPlaceMainCanary(uint8 uiProgram)
{
	SKernalProcessEntry*	psEntry;
	uint16					uiTop;
	uint8					i;

	uiTop = KERNAL_USER_STACK_CANARY;
	for (i = 0; i < KERNAL_NUM_PROCESS_PAGES; i++)
	{
		psEntry = &gasKernalProcesses[i];
		if (KernalHasRoom(psEntry, uiProgram) && ((uint16)(psEntry->uiRoomBottom + psEntry->uiRoomSize) > uiTop))
		{
			uiTop = (uint16)(psEntry->uiRoomBottom + psEntry->uiRoomSize);
		}
	}
	psEntry = KernalEntry(uiProgram);
	if (!KernalIsSlotLive(psEntry))
	{
		return;
	}
	KernalMoveStackCanary((guiKernalRunning == uiProgram) ? NULL : &psEntry->sState, uiTop);
}


//////////////////////////////////////////////////////////////////////////
//
// A thread's slot, psEntry, uiProgram's, is free again, and its stack
// room with it.
//
//////////////////////////////////////////////////////////////////////////
static void KernalFreeThread(SKernalProcessEntry* psEntry, uint8 uiProgram)
{
	psEntry->uiState = KERNAL_PROCESS_STATE_FREE;
	KernalPlaceMainCanary(uiProgram);
}


//////////////////////////////////////////////////////////////////////////
//
// The gates the running slot holds are let go: it has ended.
//
//////////////////////////////////////////////////////////////////////////
static void KernalLeaveSlotGates(void)
{
	SKernalGate*	psGate;
	uint8			i;

	for (i = 0; i < KERNAL_NUM_GATES; i++)
	{
		psGate = &gasKernalGates[i];
		if ((psGate->uiDepth > 0) && (psGate->uiHolder == guiKernalRunning))
		{
			psGate->uiDepth = 0;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The running slot has ended: the gates it holds are let go (after its
// program's resources are freed, if it was the last).  Unless it
// was a thread ending itself (KernalEndThread) its program ends too (T3:
// exit, main's return, a canary, the program asked to end): the first of
// its slots to end it gives the program its result and exit code, and
// asks the others to end.  When the last of them has, the program has
// ended: its ending (its debug report, its screen, handles, files, boards
// and banks) and its result go to whoever waits for it, and the foreground
// and its children are handed on.  Then the slot never runs again.
//
//////////////////////////////////////////////////////////////////////////
static void KernalProcessEnded(uint16 uiResult, uint16 uiExitCode)
{
	SKernalProcessEntry*	psRunning;
	SKernalProcessEntry*	psMain;
	SKernalProcessEntry*	psEntry;
	uint8					uiProcess;
	uint8					i;

	uiProcess = KernalRunningProgram();
	psRunning = KernalEntry(guiKernalRunning);
	psMain = KernalEntry(uiProcess);
	if (!(psRunning->uiFlags & KERNAL_PROCESS_THREAD_ENDED))
	{
		if (!(psMain->uiFlags & KERNAL_PROCESS_EXIT_SET))
		{
			psMain->uiResult = uiResult;
			psMain->uiExitCode = uiExitCode;
			psMain->uiFlags |= KERNAL_PROCESS_EXIT_SET;
		}
		KernalAskProgramToEnd(uiProcess, guiKernalRunning);
	}

	//Not the program's last slot: a thread that ended itself keeps its result until it is waited for (unless it was let
	//go); the main slot waits, ended, for the program's end.
	if (!KernalIsLastSlot())
	{
		KernalLeaveSlotGates();
		if (psRunning == psMain)
		{
			psRunning->uiState = KERNAL_PROCESS_STATE_EXITING;
		}
		else if ((psRunning->uiFlags & (KERNAL_PROCESS_THREAD_ENDED | KERNAL_PROCESS_LET_GO)) == KERNAL_PROCESS_THREAD_ENDED)
		{
			psRunning->uiState = KERNAL_PROCESS_STATE_ENDED;
		}
		else
		{
			KernalFreeThread(psRunning, uiProcess);
		}
		KernalEvent();
		for (;;)
		{
			KernalSchedule();
		}
	}

	//The program has ended: its threads' slots are free, the running one's too (it runs on until it is switched away from).
	KernalFreeProcessResources(uiProcess, psMain->uiExitCode);
	KernalLeaveSlotGates();
	for (i = 0; i < KERNAL_NUM_PROCESS_PAGES; i++)
	{
		psEntry = &gasKernalProcesses[i];
		if ((psEntry != psMain) && (psEntry->uiState != KERNAL_PROCESS_STATE_FREE) && (psEntry->uiProgram == uiProcess))
		{
			psEntry->uiState = KERNAL_PROCESS_STATE_FREE;
		}
	}

	//The foreground goes back to who gave it (KernalForegroundEnded).  Children are orphans: no one is left to take their
	//results, so the kernal frees an ended one now and a running one as it ends;
	//until then they run on, the kernal's.
	if (KernalProcessorNumber() == 0)
	{
		KernalForegroundEnded(uiProcess);
	}
	for (i = 0; i < KERNAL_NUM_PROCESS_PAGES; i++)
	{
		if ((gasKernalProcesses[i].uiState != KERNAL_PROCESS_STATE_FREE) && (gasKernalProcesses[i].uiParent == uiProcess) &&
			(gasKernalProcesses[i].uiProgram == KernalEntryID(i)))
		{
			gasKernalProcesses[i].uiParent = KERNAL_KERNAL_CONTEXT;
			gasKernalProcesses[i].uiFlags |= KERNAL_PROCESS_ORPHAN;
			if (gasKernalProcesses[i].uiState == KERNAL_PROCESS_STATE_ENDED)
			{
				gasKernalProcesses[i].uiState = KERNAL_PROCESS_STATE_FREE;
			}
		}
	}

	psMain->uiState = (psMain->uiFlags & KERNAL_PROCESS_ORPHAN) ? KERNAL_PROCESS_STATE_FREE : KERNAL_PROCESS_STATE_ENDED;
	KernalEvent();
	for (;;)
	{
		KernalSchedule();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Where a new process's kernal stack starts (KernalProcessEntry, from
// KernalSwitch): it runs in user mode until it exits (or is ended), then
// ends.
//
//////////////////////////////////////////////////////////////////////////
extern "C" void KernalProcessMain(void)
{
	gpsKernalPrevious->uiS = guiKernalSwitchFrom;
	if (guiKernalRunning == KERNAL_FORWARD_CONTEXT)
	{
		gfKernalForwardMain();
	}

	if (!KernalIsEndAsked())
	{
		KernalEnterUser();
	}
	else
	{
		gsKernalCall.uiExit = KERNAL_PROCESS_EXITED;
		gsKernalCall.uiExitCode = KERNAL_ENDED_EXIT_CODE;
	}
	KernalProcessEnded(gsKernalCall.uiExit, gsKernalCall.uiExitCode);
}


//////////////////////////////////////////////////////////////////////////
//
// The highest free slot's ID, 0 if all are taken.
//
//////////////////////////////////////////////////////////////////////////
static uint8 KernalFreeSlot(void)
{
	uint8	uiProcess;

	for (uiProcess = KERNAL_FIRST_PROCESS_ID; uiProcess >= KERNAL_PROCESS_BASE_ID + 2; uiProcess--)
	{
		if (KernalIsProcessID(uiProcess) && (KernalEntry(uiProcess)->uiState == KERNAL_PROCESS_STATE_FREE))
		{
			return uiProcess;
		}
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Slot uiProcess's kernal stack, a new process's frame on it.
//
//////////////////////////////////////////////////////////////////////////
static void KernalPutNewFrame(uint8 uiProcess, SKernalProcessEntry* psEntry)
{
	uint8*	puiStack;

	puiStack = KernalStackBottom((uint8)(uiProcess - KERNAL_PROCESS_BASE_ID)) + KERNAL_PROCESS_STACK_SIZE - KERNAL_NEW_FRAME_SIZE;
	KernalWriteNewFrame(puiStack);
	psEntry->uiS = (uint16)((uint32)puiStack - 1);
}


//////////////////////////////////////////////////////////////////////////
//
// Loads szPath as a new process, a child of the one running, with its
// arguments szArguments (SKernalCommandLine; KERNAL_PROCESS_BAD_ARGUMENTS
// if they are KERNAL_COMMAND_LINE_SIZE or longer), ready to run: it runs
// when the scheduler next picks it.  Unless uiFlags has
// KERNAL_PROCESS_BACKGROUND it takes the foreground if its parent has it.
// The highest free ID is given, as before there was a scheduler: the
// start up program is $FF and the first it runs $FE.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalCreateProcess(const char* szPath, const char* szArguments, uint8 uiFlags, uint8* puiProcess)
{
	return KernalCreateProcessFrom(szPath, NULL, 0, szArguments, uiFlags, puiProcess);
}


//////////////////////////////////////////////////////////////////////////
//
// KernalCreateProcess from the executable's bytes in memory, if puiBytes
// isn't NULL (a satellite's program, which MPU0 read into main memory:
// C10), else from szPath on the card.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalCreateProcessFrom(const char* szPath, const uint8* puiBytes, uint32 uiSize, const char* szArguments, uint8 uiFlags, uint8* puiProcess)
{
	SKernalProcessEntry*	psEntry;
	uint16					uiResult;
	uint8					uiProcess;

	if (strlen(szArguments) >= KERNAL_COMMAND_LINE_SIZE)
	{
		return KERNAL_PROCESS_BAD_ARGUMENTS;
	}

	uiProcess = KernalFreeSlot();
	if (uiProcess == 0)
	{
		return KERNAL_PROCESS_NO_PROCESS;
	}

	psEntry = KernalEntry(uiProcess);
	memset(psEntry, 0, sizeof(SKernalProcessEntry));
	gszKernalLoadPath = szPath;
	gpuiKernalLoadBytes = puiBytes;
	guiKernalLoadSize = uiSize;
	gszKernalLoadArguments = szArguments;
	guiKernalLoadProcess = uiProcess;
	gpsKernalLoadState = &psEntry->sState;
	KernalOnFileStack(KernalLoadJob);
	uiResult = guiKernalLoadResult;
	if (uiResult != KERNAL_PROCESS_NONE)
	{
		return uiResult;
	}

	KernalPutNewFrame(uiProcess, psEntry);
	psEntry->uiParent = KernalRunningProgram();
	psEntry->uiProgram = uiProcess;
	psEntry->uiFlags = (uint8)(uiFlags & (KERNAL_PROCESS_BACKGROUND | KERNAL_PROCESS_SHARE));
	psEntry->uiState = KERNAL_PROCESS_STATE_RUNNABLE;
	if (!(uiFlags & KERNAL_PROCESS_BACKGROUND))
	{
		KernalForegroundToChild(uiProcess);
	}
	*puiProcess = uiProcess;
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps until something may have ended, as a wait of uiTicks from uiStart
// does between its looks.  KERNAL_PROCESS_NONE, to look again; _RUNNING, out of
// time; or _ENDED, the waiter asked to end.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalSleepForEnd(uint32 uiTicks, uint32 uiStart)
{
	if ((uiTicks != KERNAL_WAIT_FOREVER) && (guiKernalTicks - uiStart >= uiTicks))
	{
		return KERNAL_PROCESS_RUNNING;
	}
	if (KernalIsEndAsked())
	{
		return KERNAL_PROCESS_ENDED;
	}
	if (uiTicks == KERNAL_WAIT_FOREVER)
	{
		KernalSleepFor(KERNAL_WAKE_EVENT, 0);
	}
	else
	{
		KernalSleepFor(KERNAL_WAKE_EVENT | KERNAL_WAKE_DEADLINE, uiTicks - (guiKernalTicks - uiStart));
	}
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// Waits up to uiTicks (KERNAL_WAIT_FOREVER: no limit) for uiProcess, a
// child of the running process, to end, and frees it: its result and exit
// code.  KERNAL_PROCESS_RUNNING if it hasn't ended in time,
// KERNAL_PROCESS_NOT_CHILD if it isn't a child, KERNAL_PROCESS_ENDED if
// the waiting process was asked to end first.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalWaitForProcess(uint8 uiProcess, uint32 uiTicks, uint16* puiExitCode)
{
	SKernalProcessEntry*	psEntry;
	uint32					uiStart;
	uint16					uiResult;

	if (!KernalIsProcessID(uiProcess))
	{
		return KERNAL_PROCESS_NOT_CHILD;
	}
	psEntry = KernalEntry(uiProcess);
	uiStart = guiKernalTicks;
	for (;;)
	{
		if ((psEntry->uiState == KERNAL_PROCESS_STATE_FREE) || (psEntry->uiProgram != uiProcess) || (psEntry->uiParent != KernalRunningProgram()))
		{
			return KERNAL_PROCESS_NOT_CHILD;
		}
		if (psEntry->uiState == KERNAL_PROCESS_STATE_ENDED)
		{
			*puiExitCode = psEntry->uiExitCode;
			psEntry->uiState = KERNAL_PROCESS_STATE_FREE;
			return psEntry->uiResult;
		}
		uiResult = KernalSleepForEnd(uiTicks, uiStart);
		if (uiResult != KERNAL_PROCESS_NONE)
		{
			return uiResult;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Asks uiProcess to end: it ends at its next way back to user mode, and
// its waits give up.  KERNAL_PROCESS_NOT_FOUND if it isn't running.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalEndProcess(uint8 uiProcess)
{
	if (!KernalIsLive(uiProcess))
	{
		return KERNAL_PROCESS_NOT_FOUND;
	}
	KernalAskProgramToEnd(uiProcess, KERNAL_KERNAL_CONTEXT);
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's main, once the start up program has ended: asks every
// process still running to end and waits until they have, then frees
// them.  The forwarding context isn't a process: it goes on.
//
//////////////////////////////////////////////////////////////////////////
void KernalEndAllProcesses(void)
{
	SKernalProcessEntry*	psEntry;
	uint8					i;
	bool					bLive;

	for (;;)
	{
		bLive = false;
		for (i = 0; i < KERNAL_NUM_PROCESS_PAGES; i++)
		{
			psEntry = &gasKernalProcesses[i];
			if (KernalIsProcessID(KernalEntryID(i)) && (KernalIsSlotLive(psEntry) || (psEntry->uiState == KERNAL_PROCESS_STATE_EXITING)))
			{
				psEntry->uiFlags |= KERNAL_PROCESS_END_ASKED;
				bLive = true;
			}
		}
		if (!bLive)
		{
			break;
		}
		KernalEvent();
		KernalSleepFor(KERNAL_WAKE_EVENT, 0);
	}
	for (i = 0; i < KERNAL_NUM_PROCESS_PAGES; i++)
	{
		if (KernalIsProcessID(KernalEntryID(i)))
		{
			gasKernalProcesses[i].uiState = KERNAL_PROCESS_STATE_FREE;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// uiProcess's state (KERNAL_PROCESS_STATE_FREE for an ID no process has),
// parent and flags.
//
//////////////////////////////////////////////////////////////////////////
uint8 KernalProcessState(uint8 uiProcess)
{
	SKernalProcessEntry*	psEntry;

	if (!KernalIsProcessID(uiProcess))
	{
		return KERNAL_PROCESS_STATE_FREE;
	}
	psEntry = KernalEntry(uiProcess);
	if (psEntry->uiProgram != uiProcess)
	{
		return KERNAL_PROCESS_STATE_FREE;
	}
	return (psEntry->uiState == KERNAL_PROCESS_STATE_EXITING) ? KERNAL_PROCESS_STATE_SLEEPING : psEntry->uiState;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8 KernalProcessParent(uint8 uiProcess)
{
	return KernalIsProcessID(uiProcess) ? KernalEntry(uiProcess)->uiParent : KERNAL_KERNAL_CONTEXT;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE uint8 KernalProcessFlags(uint8 uiProcess)
{
	return KernalIsProcessID(uiProcess) ? KernalEntry(uiProcess)->uiFlags : 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The next process ID below uiAfter that a process has (running or
// ended), 0 if none: from KERNAL_FIRST_PROCESS_ID + 1 for the first.
//
//////////////////////////////////////////////////////////////////////////
uint8 KernalNextProcess(uint8 uiAfter)
{
	uint8	uiProcess;

	for (uiProcess = (uint8)(uiAfter - 1); uiProcess >= KERNAL_PROCESS_BASE_ID + 2; uiProcess--)
	{
		if (KernalIsProcessID(uiProcess) && (KernalEntry(uiProcess)->uiState != KERNAL_PROCESS_STATE_FREE) && (KernalEntry(uiProcess)->uiProgram == uiProcess))
		{
			return uiProcess;
		}
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The program with the console's foreground, which its reads and waits
// get, by processor and ID (KernalCallerID, C12): MPU0 keeps it, and
// puts it in the shared area for the satellites.  KERNAL_KERNAL_CONTEXT
// before the start up program.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE uint16 KernalForegroundID(void)
{
	if ((KernalProcessorNumber() != 0) && gpsKernalShared)
	{
		return gpsKernalShared->uiForeground;
	}
	return guiKernalForeground;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the running call's process (KernalCallerID, a forwarded
// caller's on MPU0), or the kernal, has the foreground.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE bool KernalIsForeground(void)
{
	return KernalForegroundID() == KernalCallerID();
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: the foreground is uiProgram's (by processor and ID), told to the
// satellites, and whoever waits for it woken.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalSetForeground(uint16 uiProgram)
{
	guiKernalForeground = uiProgram;
	if (gpsKernalShared)
	{
		gpsKernalShared->uiForeground = uiProgram;
	}
	KernalEvent();
}


//////////////////////////////////////////////////////////////////////////
//
// uiProgram's entry (by processor and ID) in gauiKernalForegroundTo,
// KERNAL_FOREGROUND_NONE if it isn't a process.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint8 KernalForegroundIndex(uint16 uiProgram)
{
	if (((uiProgram >> KERNAL_DEVICE_PROCESSOR_SHIFT) >= KERNAL_MAX_PROCESSORS) || ((uint8)uiProgram < KERNAL_PROCESS_BASE_ID))
	{
		return KERNAL_FOREGROUND_NONE;
	}
	return (uint8)(((uiProgram >> KERNAL_DEVICE_PROCESSOR_SHIFT) * KERNAL_NUM_PROCESS_PAGES) + ((uint8)uiProgram - KERNAL_PROCESS_BASE_ID));
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: uiFrom, if it has the foreground, gives it to uiTo, which gives
// it back when it ends (KernalForegroundEnded).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE void KernalPassForeground(uint16 uiFrom, uint16 uiTo)
{
	uint8	uiIndex;

	uiIndex = KernalForegroundIndex(uiTo);
	if ((guiKernalForeground != uiFrom) || (uiIndex == KERNAL_FOREGROUND_NONE))
	{
		return;
	}
	gauiKernalForegroundTo[uiIndex] = uiFrom;
	KernalSetForeground(uiTo);
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: the program uiEnded (by processor and ID, on any processor) has
// ended.  Whoever it would have given the foreground back to is given it
// back by those it gave it to instead, so who has it back is always
// running; and if it has the foreground, that one has it, or else the
// start up program (or the kernal).
//
//////////////////////////////////////////////////////////////////////////
void KernalForegroundEnded(uint16 uiEnded)
{
	uint16	uiTo;
	uint8	uiIndex;
	uint8	i;

	uiIndex = KernalForegroundIndex(uiEnded);
	uiTo = (uiIndex == KERNAL_FOREGROUND_NONE) ? KERNAL_KERNAL_CONTEXT : gauiKernalForegroundTo[uiIndex];
	for (i = 0; i < KERNAL_MAX_PROCESSORS * KERNAL_NUM_PROCESS_PAGES; i++)
	{
		if (gauiKernalForegroundTo[i] == uiEnded)
		{
			gauiKernalForegroundTo[i] = uiTo;
		}
	}
	if (guiKernalForeground != uiEnded)
	{
		return;
	}
	if ((uiTo == KERNAL_KERNAL_CONTEXT) && KernalIsLive(KERNAL_FIRST_PROCESS_ID) && (uiEnded != KERNAL_FIRST_PROCESS_ID))
	{
		uiTo = KERNAL_FIRST_PROCESS_ID;
	}
	KernalSetForeground(uiTo);
}


//////////////////////////////////////////////////////////////////////////
//
// uiProcess, a new process started to run in the foreground, has it if
// its parent, the running process, has it: on a satellite, MPU0 is told
// (C12).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalForegroundToChild(uint8 uiProcess)
{
	if (!KernalIsForeground())
	{
		return;
	}
	if (KernalProcessorNumber() == 0)
	{
		KernalPassForeground(KernalRunningProgram(), uiProcess);
	}
	else
	{
		KernalTellForeground(KernalRunningProgram(), uiProcess);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: the running call's process (KernalCallerID), which has the
// foreground, gives it to uiProgram (by processor and ID, C12), which
// gives it back when it ends.  KERNAL_PROCESS_NOT_FOREGROUND if the
// caller hasn't it, KERNAL_PROCESS_NOT_FOUND if uiProgram isn't running:
// a satellite's caller's own processor's are checked there
// (KernalCallProgram), MPU0's here, and another satellite's only if MPU0
// started them (KernalIsRemoteRunning).
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalGiveForeground(uint16 uiProgram)
{
	uint16	uiCaller;
	uint8	uiProcessor;

	uiCaller = KernalCallerID();
	if (guiKernalForeground != uiCaller)
	{
		return KERNAL_PROCESS_NOT_FOREGROUND;
	}
	if (uiProgram == uiCaller)
	{
		return KERNAL_PROCESS_NONE;
	}
	uiProcessor = (uint8)(uiProgram >> KERNAL_DEVICE_PROCESSOR_SHIFT);
	if ((uiProcessor == 0) ? !KernalIsLive((uint8)uiProgram) : ((uiProcessor != (uiCaller >> KERNAL_DEVICE_PROCESSOR_SHIFT)) && !KernalIsRemoteRunning(uiProgram)))
	{
		return KERNAL_PROCESS_NOT_FOUND;
	}
	KernalPassForeground(uiCaller, uiProgram);
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// The next gate of those in *puiGates, psGate being its first bit's: that
// gate, with *puiGates its and the rest's bits, NULL if there are none.
// Every device call comes here three times with interrupts off, so it
// passes a byte of none at once.
//
//////////////////////////////////////////////////////////////////////////
static SKernalGate* KernalNextGate(SKernalGate* psGate, uint32* puiGates)
{
	uint32	uiGates;
	uint8	uiBits;

	uiGates = *puiGates;
	if (uiGates == 0)
	{
		return NULL;
	}
	while ((uint8)uiGates == 0)
	{
		uiGates >>= 8;
		psGate += 8;
	}
	for (uiBits = (uint8)uiGates; !(uiBits & 1); uiBits >>= 1)
	{
		uiGates >>= 1;
		psGate++;
	}
	*puiGates = uiGates;
	return psGate;
}


//////////////////////////////////////////////////////////////////////////
//
// Takes the gates uiGates (KERNAL_GATE bits), all at once: sleeps while
// another process has any of them.  The running process may take a gate
// it has again; each take is let go by a KernalLeaveGates.  A process
// that finds a gate free that another slept for lets that one have it
// first, sleeping for a tick: a program that leaves a gate and at once
// takes it again, as a wait for a key does, would otherwise keep it from
// an ending process (KernalCloseDrivers) for ever.  It steps aside only
// once, so it never waits for a process that waits for it.
//
//////////////////////////////////////////////////////////////////////////
void KernalTakeGates(uint32 uiGates)
{
	SKernalGate*	psGate;
	uint32			uiRest;
	uint8			uiRunning;
	bool			bFree;
	bool			bStepAside;

	uiRunning = guiKernalRunning;
	bStepAside = !gbKernalOnFileStack && gbKernalSchedulerRunning;
	for (;;)
	{
		bFree = true;
		uiRest = uiGates;
		for (psGate = KernalNextGate(gasKernalGates, &uiRest); psGate; uiRest >>= 1, psGate = KernalNextGate(psGate + 1, &uiRest))
		{
			if ((psGate->uiDepth > 0) && (psGate->uiHolder != uiRunning))
			{
				bFree = false;
				if (psGate->uiWaiter == KERNAL_GATE_NO_WAITER)
				{
					psGate->uiWaiter = uiRunning;
				}
			}
			else if (bStepAside && (psGate->uiDepth == 0) && (psGate->uiWaiter != KERNAL_GATE_NO_WAITER) && (psGate->uiWaiter != uiRunning))
			{
				bFree = false;
			}
		}
		if (bFree)
		{
			break;
		}
		if (bStepAside)
		{
			bStepAside = false;
			KernalSleepFor(KERNAL_WAKE_DEADLINE, 1);
		}
		else
		{
			KernalSleepForEvent();
		}
	}
	uiRest = uiGates;
	for (psGate = KernalNextGate(gasKernalGates, &uiRest); psGate; uiRest >>= 1, psGate = KernalNextGate(psGate + 1, &uiRest))
	{
		psGate->uiHolder = uiRunning;
		psGate->uiDepth++;
		if (psGate->uiWaiter == uiRunning)
		{
			psGate->uiWaiter = KERNAL_GATE_NO_WAITER;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Lets go of one take of each of the gates uiGates (KernalTakeGates): a
// gate no longer held wakes the processes sleeping for it.
//
//////////////////////////////////////////////////////////////////////////
void KernalLeaveGates(uint32 uiGates)
{
	SKernalGate*	psGate;
	uint32			uiRest;
	bool			bFreed;

	bFreed = false;
	uiRest = uiGates;
	for (psGate = KernalNextGate(gasKernalGates, &uiRest); psGate; uiRest >>= 1, psGate = KernalNextGate(psGate + 1, &uiRest))
	{
		if (psGate->uiDepth > 0)
		{
			psGate->uiDepth--;
			bFreed |= psGate->uiDepth == 0;
		}
	}
	if (bFreed)
	{
		KernalEvent();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The bottom of the lowest stack room of uiSize bytes in uiProgram's bank
// 0 that none of its threads' has, from KERNAL_USER_STACK_CANARY up (first
// fit), which leaves its main stack KERNAL_THREAD_MAIN_ROOM bytes below
// where it is now (T1, T3); 0 if there is none.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalFindRoom(uint8 uiProgram, uint16 uiSize)
{
	SKernalProcessEntry*	psEntry;
	uint32					uiBottom;
	uint32					uiEnd;
	uint16					uiMainS;
	uint8					i;
	bool					bMoved;

	uiBottom = KERNAL_USER_STACK_CANARY;
	do
	{
		bMoved = false;
		for (i = 0; i < KERNAL_NUM_PROCESS_PAGES; i++)
		{
			psEntry = &gasKernalProcesses[i];
			uiEnd = (uint32)psEntry->uiRoomBottom + psEntry->uiRoomSize;
			if (KernalHasRoom(psEntry, uiProgram) && (uiBottom < uiEnd) && (psEntry->uiRoomBottom < uiBottom + uiSize))
			{
				uiBottom = uiEnd;
				bMoved = true;
			}
		}
	}
	while (bMoved);

	uiMainS = (guiKernalRunning == uiProgram) ? gsKernalCall.uiUserS : KernalEntry(uiProgram)->sState.sCall.uiUserS;
	if (uiBottom + uiSize + KERNAL_CANARY_SIZE + KERNAL_THREAD_MAIN_ROOM > uiMainS)
	{
		return 0;
	}
	return (uint16)uiBottom;
}


//////////////////////////////////////////////////////////////////////////
//
// Starts a thread of the running program (T3): it runs uiEntry with
// uiArgument, through uiStart (HCP65/User's thread start), on a stack of
// uiStackSize bytes (KERNAL_THREAD_STACK_SIZE if 0, else rounded up to a
// multiple of 256) in the program's bank 0, sharing all the rest; its ID
// in *puiThread.  KERNAL_PROCESS_NO_PROCESS if every slot is taken,
// KERNAL_PROCESS_NO_MEMORY if there is no room for its stack,
// KERNAL_PROCESS_ENDED if the program is being ended.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalStartThread(uint32 uiStart, uint32 uiEntry, uint32 uiArgument, uint32 uiStackSize, uint32 uiBlockStart, uint32 uiBlockSize, uint8* puiThread)
{
	SKernalProcessEntry*	psEntry;
	uint32					uiSize;
	uint32					uiBlock;
	uint16					uiBottom;
	uint8					uiProgram;
	uint8					uiThread;

	if (KernalIsEndAsked())
	{
		return KERNAL_PROCESS_ENDED;
	}
	uiProgram = KernalRunningProgram();
	//The room: the thread's copy of the thread_local data at its bottom, then the stack's canary (so a stack grown too far
	//writes over the canary before the data), then the stack.  T6
	uiBlock = (uiBlockSize + 1) & ~(uint32)1;
	uiSize = (uiStackSize == 0) ? KERNAL_THREAD_STACK_SIZE : uiStackSize;
	uiSize = (uiSize + uiBlock + 0xFF) & ~(uint32)0xFF;
	if ((uiSize < KERNAL_THREAD_MIN_STACK) || (uiSize > KERNAL_THREAD_MAX_STACK) || (uiBlockSize > KERNAL_THREAD_MAX_STACK))
	{
		return KERNAL_PROCESS_NO_MEMORY;
	}
	uiThread = KernalFreeSlot();
	if (uiThread == 0)
	{
		return KERNAL_PROCESS_NO_PROCESS;
	}
	uiBottom = KernalFindRoom(uiProgram, (uint16)uiSize);
	if (uiBottom == 0)
	{
		return KERNAL_PROCESS_NO_MEMORY;
	}

	psEntry = KernalEntry(uiThread);
	memset(psEntry, 0, sizeof(SKernalProcessEntry));
	KernalClearUser(uiBottom, (uint16)uiBlock);
	KernalThreadState((uint16)(uiBottom + uiBlock), (uint16)(uiBottom + uiSize - 1), uiStart, uiEntry, uiArgument, (int32)uiBottom - (int32)uiBlockStart, &psEntry->sState);
	KernalPutNewFrame(uiThread, psEntry);
	psEntry->uiParent = KERNAL_KERNAL_CONTEXT;
	psEntry->uiProgram = uiProgram;
	psEntry->uiRoomBottom = uiBottom;
	psEntry->uiRoomSize = (uint16)uiSize;
	psEntry->uiState = KERNAL_PROCESS_STATE_RUNNABLE;
	KernalPlaceMainCanary(uiProgram);
	*puiThread = uiThread;
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// Ends the running thread with uiResult, which KernalWaitForThread takes
// (T3): it goes on to KernalProcessEnded as the exit call does.  A
// program's main slot isn't a thread: KERNAL_PROCESS_NOT_FOUND.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalEndThread(uint32 uiResult)
{
	SKernalProcessEntry*	psRunning;

	if (guiKernalRunning == KernalRunningProgram())
	{
		return KERNAL_PROCESS_NOT_FOUND;
	}
	psRunning = KernalEntry(guiKernalRunning);
	psRunning->uiThreadResult = uiResult;
	psRunning->uiFlags |= KERNAL_PROCESS_THREAD_ENDED;
	gsKernalCall.uiExit = KERNAL_PROCESS_EXITED;
	gsKernalCall.uiExitCode = 0;
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// The table entry of uiThread if it is a thread of the running program
// that hasn't been let go or waited for, not the running one: NULL if it
// isn't.
//
//////////////////////////////////////////////////////////////////////////
static SKernalProcessEntry* KernalOwnThread(uint8 uiThread)
{
	SKernalProcessEntry*	psEntry;
	uint8					uiProgram;

	uiProgram = KernalRunningProgram();
	if (!KernalIsProcessID(uiThread) || (uiThread == uiProgram) || (uiThread == guiKernalRunning))
	{
		return NULL;
	}
	psEntry = KernalEntry(uiThread);
	if ((psEntry->uiState == KERNAL_PROCESS_STATE_FREE) || (psEntry->uiProgram != uiProgram) || (psEntry->uiFlags & KERNAL_PROCESS_LET_GO))
	{
		return NULL;
	}
	return psEntry;
}


//////////////////////////////////////////////////////////////////////////
//
// Waits up to uiTicks (KERNAL_WAIT_FOREVER: no limit) for uiThread, a
// thread of the running program, to end, and frees its slot and stack: its
// result in *puiResult (T3).  KERNAL_PROCESS_RUNNING if it hasn't ended in
// time, KERNAL_PROCESS_NOT_CHILD if it isn't such a thread (or was let go
// or waited for), KERNAL_PROCESS_ENDED if the waiter was asked to end
// first.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalWaitForThread(uint8 uiThread, uint32 uiTicks, uint32* puiResult)
{
	SKernalProcessEntry*	psEntry;
	uint32					uiStart;
	uint16					uiResult;

	uiStart = guiKernalTicks;
	for (;;)
	{
		psEntry = KernalOwnThread(uiThread);
		if (psEntry == NULL)
		{
			return KERNAL_PROCESS_NOT_CHILD;
		}
		if (psEntry->uiState == KERNAL_PROCESS_STATE_ENDED)
		{
			*puiResult = psEntry->uiThreadResult;
			KernalFreeThread(psEntry, KernalRunningProgram());
			return KERNAL_PROCESS_NONE;
		}
		uiResult = KernalSleepForEnd(uiTicks, uiStart);
		if (uiResult != KERNAL_PROCESS_NONE)
		{
			return uiResult;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Lets uiThread go (T3): nothing will wait for it, and its slot and stack
// are freed as it ends (now if it has).  KERNAL_PROCESS_NOT_CHILD as
// KernalWaitForThread.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalLetGoThread(uint8 uiThread)
{
	SKernalProcessEntry*	psEntry;

	psEntry = KernalOwnThread(uiThread);
	if (psEntry == NULL)
	{
		return KERNAL_PROCESS_NOT_CHILD;
	}
	if (psEntry->uiState == KERNAL_PROCESS_STATE_ENDED)
	{
		KernalFreeThread(psEntry, KernalRunningProgram());
	}
	else
	{
		psEntry->uiFlags |= KERNAL_PROCESS_LET_GO;
	}
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// Gives the rest of the running slot's turn to the next that can run, if
// any can: resident, a call of its own, as a program may yield often
// where the thread calls are seldom code.
//
//////////////////////////////////////////////////////////////////////////
void KernalYield(void) noexcept
{
	uint8	uiIndex;

	uiIndex = KernalPickNext();
	if ((uiIndex < KERNAL_NUM_ENTRIES) && (&gasKernalProcesses[uiIndex] != KernalEntry(guiKernalRunning)))
	{
		KernalSwitchTo(uiIndex);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// COP KERNAL_CALL_THREAD from a program: the thread call's block at
// uiAddress (HCP65User.h's SKernalThreadCall).  On the slot's own kernal
// stack, as a wait sleeps.  A seldom entry (a program starts and waits
// for threads seldom).
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalCallThread(uint32 uiAddress)
{
	SKernalThreadCall	sCall;
	uint16				uiResult;
	uint8				uiThread;

	if (!KernalIsProcessID(guiKernalRunning) || !KernalCopyFromUser((uint8*)&sCall, uiAddress, sizeof(SKernalThreadCall)))
	{
		return KERNAL_PROCESS_BAD_ADDRESS;
	}

	uiResult = KERNAL_PROCESS_NONE;
	switch (sCall.uiCall)
	{
	case KERNAL_THREAD_CALL_START:
		uiThread = 0;
		uiResult = KernalStartThread(sCall.uiStart, sCall.uiEntry, sCall.uiArgument, sCall.uiValue, sCall.uiBlockStart, sCall.uiBlockSize, &uiThread);
		sCall.uiResult = uiThread;
		break;

	case KERNAL_THREAD_CALL_END:
		return KernalEndThread(sCall.uiArgument);

	case KERNAL_THREAD_CALL_WAIT:
		uiResult = KernalWaitForThread((uint8)sCall.uiThread, sCall.uiValue, &sCall.uiResult);
		break;

	case KERNAL_THREAD_CALL_LET_GO:
		return KernalLetGoThread((uint8)sCall.uiThread);

	case KERNAL_THREAD_CALL_ID:
		sCall.uiResult = guiKernalRunning;
		break;

	default:
		return KERNAL_PROCESS_BAD_ADDRESS;
	}
	if (!KernalCopyToUser(uiAddress, (const uint8*)&sCall, sizeof(SKernalThreadCall)))
	{
		return KERNAL_PROCESS_BAD_ADDRESS;
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps the running slot until another of its program's calls
// KernalWakeAddress on uiAddress, for up to uiTicks (KERNAL_WAIT_FOREVER:
// no limit), but only if the word at uiAddress in the program's memory
// holds uiValue: read here, where nothing else runs between the look and
// the sleep, so no wake is lost.  A word in a low bank is read through
// the copier.  KERNAL_PROCESS_NONE if it was woken or the word didn't
// hold uiValue, KERNAL_PROCESS_RUNNING if the time ran out,
// KERNAL_PROCESS_ENDED if the slot was asked to end,
// KERNAL_PROCESS_BAD_ADDRESS if the word isn't the program's.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalWaitOnAddress(uint32 uiAddress, uint16 uiValue, uint32 uiTicks)
{
	SKernalProcessEntry*	psRunning;
	uint32					uiStart;
	uint16					uiWord;

	if ((uiAddress == 0) || !KernalIsProcessID(guiKernalRunning) || !KernalCopyFromUser((uint8*)&uiWord, uiAddress, sizeof(uint16)))
	{
		return KERNAL_PROCESS_BAD_ADDRESS;
	}
	if (uiWord != uiValue)
	{
		return KERNAL_PROCESS_NONE;
	}

	psRunning = KernalEntry(guiKernalRunning);
	psRunning->uiWaitAddress = uiAddress;
	uiStart = guiKernalTicks;
	for (;;)
	{
		if (KernalIsEndAsked())
		{
			psRunning->uiWaitAddress = 0;
			return KERNAL_PROCESS_ENDED;
		}
		if (uiTicks == KERNAL_WAIT_FOREVER)
		{
			KernalSleepFor(KERNAL_WAKE_ADDRESS, 0);
		}
		else
		{
			if (guiKernalTicks - uiStart >= uiTicks)
			{
				psRunning->uiWaitAddress = 0;
				return KERNAL_PROCESS_RUNNING;
			}
			KernalSleepFor(KERNAL_WAKE_ADDRESS | KERNAL_WAKE_DEADLINE, uiTicks - (guiKernalTicks - uiStart));
		}
		if (psRunning->uiWaitAddress == 0)
		{
			return KERNAL_PROCESS_NONE;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Wakes up to uiCount of the running program's slots sleeping in
// KernalWaitOnAddress on uiAddress (T4): how many it woke.  They run when
// the scheduler next picks them.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalWakeAddress(uint32 uiAddress, uint16 uiCount)
{
	SKernalProcessEntry*	psEntry;
	uint16					uiWoken;
	uint8					uiProgram;
	uint8					i;

	uiProgram = KernalRunningProgram();
	uiWoken = 0;
	for (i = 0; (i < KERNAL_NUM_PROCESS_PAGES) && (uiWoken < uiCount) && (uiAddress != 0); i++)
	{
		psEntry = &gasKernalProcesses[i];
		if ((psEntry->uiState == KERNAL_PROCESS_STATE_SLEEPING) && (psEntry->uiProgram == uiProgram) && (psEntry->uiWaitAddress == uiAddress))
		{
			psEntry->uiWaitAddress = 0;
			uiWoken++;
		}
	}
	return uiWoken;
}

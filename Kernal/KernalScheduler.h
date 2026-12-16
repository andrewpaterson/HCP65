#ifndef __KERNAL_SCHEDULER_H__
#define __KERNAL_SCHEDULER_H__
#include "BaseLib/PrimitiveTypes.h"
#include "KernalProcess.h"


//The scheduler (MultiprocessingPlan.txt part A).  Up to KERNAL_NUM_PROCESSES processes run side by side, each with a
//kernal stack of its own in bank 0, below the start up's (KERNAL_STACK_TOP, $BFFF), which the kernal's main keeps.
//
//Kernel mode is never preempted.  A process is switched away from only when it sleeps in a kernal call (a driver's
//wait, a process waited for, a gate another holds) or on its way back to user mode: at the timer's tick once its slice
//(KERNAL_SLICE_TICKS) is over, or when an interrupt has woken the foreground process (KernalPreemptCheck, from
//Start.asm's NMI and IRQ handlers).  Never while the copier runs, which is user mode inside a kernal call.  So drivers
//need no locks but against their interrupts, and the gates (KernalTakeGates): one process at a time in a board's driver,
//the console and the screen.
//
//A sleeper is woken by what it sleeps for: an interrupt or the timer's tick (KernalSleepForInterrupt, which a driver's
//WaitFor and the kernal's other waits use: each then looks again at what it waits for), a kernal event
//(KernalSleepForEvent: a process ended, a gate let go, the foreground given), or a tick it set (KernalSleepTicks).
//Asking a process to end (KernalEndProcess) wakes it too; its waits then give up.  The kernal runs with interrupts
//disabled (they are taken while it waits), so nothing can come between looking at a condition and sleeping on it.
//
//When nothing can run the processor waits for an interrupt on the stack of whichever process went to sleep last.
//Design page: Docs/hcp65/design/kernal.md


#define KERNAL_PROCESS_BASE_ID		0xF0		//The remap table's pages KERNAL_PROCESS_BASE_ID to $FF: process IDs, the copier's
#define KERNAL_NUM_PROCESS_PAGES	16			//and two kept for the Full Mainboard's calls from other processors.
#define KERNAL_NUM_PROCESSES		13			//$FF to $FC, then $FA to $F2.
#define KERNAL_KERNAL_CONTEXT		0			//The kernal's main (KernalLate), which runs the start up program: not a process.
#define KERNAL_FORWARD_CONTEXT		0xF0		//Mainboard Full: the forwarding context (KernalStartForwarding), not a process.

#define KERNAL_SLICE_TICKS			5			//A process's turn: 5 ticks of 3.90625ms (KERNAL_TICK_SPEED), 19.5ms.

//The kernal stacks: the main one at the top, then one per process below it, $FF's highest ($F2 to $FA, then $FC to
//$FF, from the lowest up), and the file stack above bank 0's status, which the calls that never sleep share
//(KernalOnFileStack).  Each has KERNAL_CANARY_SIZE bytes of canary at its bottom, checked when its process is switched
//away from (the file stack's after each use).  Measured in TestHCP65Lib's Boot test (2026-12-09): main 4880 bytes, a
//process 1122, the file stack 4624.  A process's would be 3.4KB if the calls' handlers were inlined into one frame
//(KERNAL_NO_INLINE).
#define KERNAL_STACK_TOP			0xBFFF
#define KERNAL_MAIN_STACK_SIZE		0x2000		//$A000 to $BFFF.
#define KERNAL_PROCESS_STACK_SIZE	0x0C00
#define KERNAL_PROCESS_STACKS_TOP	(KERNAL_STACK_TOP - KERNAL_MAIN_STACK_SIZE)		//$9FFF: $FF's top; $F2's bottom is $0400.
#define KERNAL_FILE_STACK_TOP		0xFEFF		//The file stack (KernalOnFileStack), below the stubs and vectors at $FF00.
#define KERNAL_FILE_STACK_SIZE		0x2F00		//$D000 to $FEFF.
#define KERNAL_FILE_STACK_BOTTOM	(KERNAL_FILE_STACK_TOP + 1 - KERNAL_FILE_STACK_SIZE)
#define KERNAL_FILE_STACK_OWNER		0x01		//KERNAL_STATE_KERNAL_STACK's uiBootResult when the file stack overflowed.
#define KERNAL_FORWARD_STACK_BOTTOM	0xC200		//The forwarding context's stack: $C200 to $CFFF, above the status and the
#define KERNAL_FORWARD_STACK_SIZE	0x0E00		//NMIs' pages (KernalProcessors.h's KERNAL_NMI_PAGE) (Q25).

//What a process is.
#define KERNAL_PROCESS_STATE_FREE		0
#define KERNAL_PROCESS_STATE_RUNNABLE	1
#define KERNAL_PROCESS_STATE_SLEEPING	2
#define KERNAL_PROCESS_STATE_ENDED		3		//It has exited: its result and exit code wait to be taken (KernalWaitForProcess).
#define KERNAL_PROCESS_STATE_EXITING	4		//A program's main slot that has ended while its threads still run: the program
												//ends with the last of them (ThreadsPlan.txt T3).

//What a process was started with (KernalCreateProcess) and has been asked.
#define KERNAL_PROCESS_BACKGROUND	0x01		//Started without waiting (the start call): not the foreground.
#define KERNAL_PROCESS_SHARE		0x02		//Its writes to the console are shown even in the background.
#define KERNAL_PROCESS_END_ASKED	0x04		//KernalEndProcess: it ends at its next way back to user mode.
#define KERNAL_PROCESS_ORPHAN		0x08		//Its parent ended first: it is the kernal's, freed as it ends.
#define KERNAL_PROCESS_THREAD_ENDED	0x10		//A thread that ended itself (KernalEndThread), not its program.
#define KERNAL_PROCESS_LET_GO		0x20		//A thread let go (KernalLetGoThread): freed as it ends, never waited for.
#define KERNAL_PROCESS_EXIT_SET		0x40		//A program's main slot: the first of its slots to end the program has given it
												//its result and exit code.

//The gates (KernalTakeGates): a bit for each device slot (KernalDevices.h's KERNAL_NUM_DEVICE_SLOTS, fewer than 24),
//then the console's and the screen's own.
#define KERNAL_GATE_CONSOLE			24
#define KERNAL_GATE_SCREEN			25
#define KERNAL_GATE_FORWARD			26			//A satellite's one forwarded call at a time (KernalProcessors.h).
#define KERNAL_NUM_GATES			27
#define KERNAL_GATE_NO_WAITER		KERNAL_KERNAL_CONTEXT	//No process waits for the gate (KernalTakeGates).
#define KERNAL_GATE(uiSlot)			(1ul << (uiSlot))


void	KernalInitScheduler(void);
extern "C" KERNAL_NO_INLINE void	KernalDebugSlotTable(void);	//A seldom entry (HCP65Kernal.vcxproj).
extern "C" KERNAL_NO_INLINE uint16	KernalCallThread(uint32 uiAddress);	//COP KERNAL_CALL_THREAD (a seldom entry, Kernal.h): a thread
																		//call's block (HCP65User.h's SKernalThreadCall).
void	KernalYield(void) noexcept;				//COP KERNAL_CALL_YIELD (noexcept, as HCP65User.h declares it).
uint16	KernalWaitOnAddress(uint32 uiAddress, uint16 uiValue, uint32 uiTicks);	//COP KERNAL_CALL_WAIT_ADDRESS.
uint16	KernalWakeAddress(uint32 uiAddress, uint16 uiCount);					//COP KERNAL_CALL_WAKE_ADDRESS.
void	KernalStartForwarding(void);
KERNAL_NO_INLINE uint16	KernalCallerID(void);
KERNAL_NO_INLINE bool	KernalIsCallerRemote(void);
KERNAL_NO_INLINE uint8	KernalCallerOwner(uint16 uiCaller);
bool	KernalIsRemoteOwner(uint8 uiOwner);
uint8	KernalLoad(void);
bool	KernalCanSleepForCall(void);

extern uint8	guiKernalForwardPage;
extern uint16	guiKernalForwardCaller;
bool	KernalIsSchedulerRunning(void);

uint16	KernalCreateProcess(const char* szPath, const char* szArguments, uint8 uiFlags, uint8* puiProcess);
uint16	KernalCreateProcessFrom(const char* szPath, const uint8* puiBytes, uint32 uiSize, const char* szArguments, uint8 uiFlags, uint8* puiProcess);
uint16	KernalWaitForProcess(uint8 uiProcess, uint32 uiTicks, uint16* puiExitCode);
uint16	KernalEndProcess(uint8 uiProcess);
void	KernalEndAllProcesses(void);
bool	KernalIsEndAsked(void);
uint8	KernalProcessState(uint8 uiProcess);
uint8	KernalProcessParent(uint8 uiProcess);
KERNAL_NO_INLINE uint8	KernalProcessFlags(uint8 uiProcess);
uint8	KernalNextProcess(uint8 uiAfter);

void	KernalSleepForInterrupt(void);
void	KernalSleepForEvent(void);
void	KernalSleepForEventOrTicks(uint32 uiTicks);
bool	KernalSleepTicks(uint32 uiTicks);
void	KernalEvent(void);

KERNAL_NO_INLINE uint16	KernalForegroundID(void);
KERNAL_NO_INLINE bool	KernalIsForeground(void);
uint16	KernalGiveForeground(uint16 uiProgram);
KERNAL_NO_INLINE void	KernalPassForeground(uint16 uiFrom, uint16 uiTo);
void	KernalForegroundEnded(uint16 uiEnded);
KERNAL_NO_INLINE uint8	KernalCallerFlags(void);

extern uint8	guiKernalForwardFlags;

#define KERNAL_FOREGROUND_NONE		0xFF		//KernalForegroundIndex: not a process.

bool	KernalIsProcessID(uint8 uiProcess);
KERNAL_NO_INLINE bool	KernalIsLive(uint8 uiProcess);
void	KernalTakeGates(uint32 uiGates);
void	KernalLeaveGates(uint32 uiGates);

void	KernalOnFileStack(void (*fJob)(void));

extern "C" void	KernalPreemptCheck(void);		//Start.asm's NMI and IRQ handlers, from user mode.
void	KernalCallSeen(bool bInterruptsOff);		//KernalCopCall: a call made with I clear ends a stretch with I set (T5).
extern "C" void	KernalSwitch(void) noexcept;	//Start.asm: saves S (guiKernalSwitchFrom), takes guiKernalSwitchTo.
extern "C" void	KernalProcessEntry(void) noexcept;	//Start.asm: where a new process's kernal stack starts.
extern "C" void	KernalProcessMain(void);
extern "C" void	KernalRunOnFileStack(void) noexcept;	//Start.asm: KernalFileStackMain with S at KERNAL_FILE_STACK_TOP.
extern "C" void	KernalFileStackMain(void);

extern "C" uint16	guiKernalSwitchFrom;
extern "C" uint16	guiKernalSwitchTo;
extern "C" uint16	guiKernalSliceStart;		//The tick's low word when the running process's turn began.
extern "C" uint16	guiKernalFileStackFrom;		//KernalRunOnFileStack: S to go back to.


#endif // __KERNAL_SCHEDULER_H__

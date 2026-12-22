//threads.exe, TestHCP65KernalThreads's program (TestHCP65Kernal.cpp): a program's threads (Kernal/ThreadsPlan.txt
//B2 to C1).  Run as the start up program (argument 0) it starts threads and checks what the thread calls
//(HCP65User.h's KernalStartThread and the rest) do; a lock on KernalWaitOnAddress that eight threads count under;
//the heap and shared memory one thread maps seen by another; that code with I set isn't switched away from until
//a whole turn more (T5), from the first tick that finds it, though its turn ran on in a kernal call; each thread's own thread_local objects, made as it starts and destroyed as it ends (T6); and
//a static local that a second thread reaches while the first is making it, which it waits for (T7); and Libc65 in a
//program with threads (its project defines __HCP65_THREADS__: D1), errno each thread's own, exceptions thrown and
//caught on two threads at once, malloc and free from four, and memcpy, memmove and memset from four, whose block moves
//change their own code; and how deep a thread doing ordinary Libc65 work goes
//into its stack, within BaseLib's CNativeThread's 3KB default (ThreadsPlan.txt Q13).  And it runs copies of itself, which do as their argument says.  It exits with the line of the
//check that failed, 0 if none did.
//  1  A thread whose stack grows past its canary (into another's room) at its next kernal call: the program ends
//     with KERNAL_RESULT_STACK_OVERFLOW.
//  2  Starts threads that spin without kernal calls and one that sleeps, and returns THREADS_RETURNED from main: every
//     thread ends with it.
//  3  Starts threads that spin without kernal calls, and spins in main: ended by its parent (KernalEndProgram).
//  4  A thread calls exit(THREADS_EXITED) while main waits for it: the program ends with that exit code.
//  5  Takes heap until the kernal gives it low banks, and has eight threads count under a lock whose word is in them.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <exception>
#include <atomic>
#include "HCP65User.h"


#define THREADS_PATH		"\\threads.exe"
#define THREADS_OVERFLOW	1
#define THREADS_RETURN		2
#define THREADS_ENDED		3
#define THREADS_EXIT		4
#define THREADS_LOW			5
#define THREADS_RETURNED	77
#define THREADS_EXITED		55
#define THREADS_SLOTS		12		//Threads that can run beside main when it runs alone: 13 slots, main's one of them.
#define THREADS_SMALL_STACK	512
#define THREADS_SPINNERS	3
#define THREADS_LOCKERS		8
#define THREADS_LOCK_ROUNDS	100
#define THREADS_HEAP_SIZE	0x30000		//More than a bank: the heap grows by banks the kernal maps.
#define THREADS_SHARED_BANK	0x800000	//Where a thread shares a block: Libc65's heap takes small blocks' banks from its
										//bottom and big blocks' from its top (THREADS_HEAP_SIZE's, kept as a spare).
#define THREADS_LOW_STEP	0x8000		//What the low bank run takes at a time until the kernal gives low banks.
#define THREADS_LOW_STEPS	1000
#define THREADS_LONG_PATH	"\\held.tmp"	//A file written by a kernal call that runs on past two turns (T5).
#define THREADS_LONG_SIZE	16384		//32 sectors: their streams alone take 50ms, and two turns are 40ms.
#define THREADS_SPIN_STEPS	1000	//A spin's steps of user code between its looks at the ticks, so the timer's NMI finds it in
									//user mode, where it looks at I (T5), nearly every tick, not in KernalGetTicks.

#define THREADS_MEASURED_STACK	0x0C00	//BaseLib's KernalThreads_W65C816.h's KERNAL_THREADS_STACK_SIZE: what a CNativeThread gets.
#define THREADS_STACK_PAINT		0xA5

#define THREADS_CHECK(bTrue)	if (!(bTrue)) { return __LINE__; }


static volatile uint16	guiThreadsGo;
static volatile uint16	gauiThreadsCounts[THREADS_SLOTS + 1];
static volatile uint16	guiThreadsProgram;
static void* volatile	gpvThreadsLocal;
static char				gszArguments[KERNAL_NUMBER_ARGUMENTS];
static std::atomic<uint16>* volatile	gpThreadsLock;
static volatile uint16* volatile		gpuiThreadsCount;
static volatile uint16					guiThreadsWaits;
static uint8							gauiThreadsLong[THREADS_LONG_SIZE];

extern "C" void	ThreadsInterruptsOff(void) noexcept;		//ThreadsTest.asm.
extern "C" void	ThreadsInterruptsOn(void) noexcept;

//Each thread's own (T6): made as the thread starts, from the tinit table, and destroyed as it ends.
static volatile uint16	guiThreadsMade;
static volatile uint16	guiThreadsDestroyed;
struct SThreadsLocal
{
	uint16	uiValue;

	SThreadsLocal() : uiValue(6) { guiThreadsMade++; }
	~SThreadsLocal() { guiThreadsDestroyed++; }
};
static thread_local uint16			gtuiThreadsValue = 4;
static thread_local SThreadsLocal	gtsThreadsLocal;

//A static local slow to make (T7): its constructor sleeps, so another thread reaches it while it is made.
static volatile uint16	guiThreadsSlowMade;
struct SThreadsSlow
{
	uint16	uiValue;

	SThreadsSlow() { guiThreadsSlowMade++; KernalSleep(5); uiValue = 42; }
};


//////////////////////////////////////////////////////////////////////////
//
// Returns its argument plus one.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsAdd(void* pvArgument)
{
	return (void*)((uint32)pvArgument + 1);
}


//////////////////////////////////////////////////////////////////////////
//
// Adds 1000 to main's local its argument points at, keeps where its own
// local is, and returns its thread's ID, its program's ID kept.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsWrite(void* pvArgument)
{
	uint16*				puiMain;
	volatile uint16		uiMine;

	puiMain = (uint16*)pvArgument;
	uiMine = *puiMain;
	*puiMain = (uint16)(uiMine + 1000);
	gpvThreadsLocal = (void*)&uiMine;
	guiThreadsProgram = KernalProgramID();
	return (void*)(uint32)KernalThreadID();
}


//////////////////////////////////////////////////////////////////////////
//
// Counts in its slot of gauiThreadsCounts, giving way each time, until
// guiThreadsGo: returns its argument.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsSpin(void* pvArgument)
{
	uint16	uiIndex;

	uiIndex = (uint16)(uint32)pvArgument;
	while (!guiThreadsGo)
	{
		gauiThreadsCounts[uiIndex]++;
		KernalYield();
	}
	return pvArgument;
}


//////////////////////////////////////////////////////////////////////////
//
// Spins for ever without a kernal call.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsSpinForEver(void* pvArgument)
{
	for (;;)
	{
		gauiThreadsCounts[0]++;
	}
	return pvArgument;
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps for ever, a tick at a time.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsSleepForEver(void* pvArgument)
{
	for (;;)
	{
		KernalSleep(1);
	}
	return pvArgument;
}


//////////////////////////////////////////////////////////////////////////
//
// Ends itself with 99 (KernalEndThread), never returning.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsEnd(void* pvArgument)
{
	KernalEndThread((void*)99);
	return pvArgument;
}


//////////////////////////////////////////////////////////////////////////
//
// A local of more than its stack (THREADS_SMALL_STACK * 2), written, then
// a kernal call.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsDeep(void* pvArgument)
{
	volatile uint8	auiDeep[THREADS_SMALL_STACK * 3];
	uint16			uiSum;
	uint16			i;

	for (i = 0; i < sizeof(auiDeep); i++)
	{
		auiDeep[i] = (uint8)i;
	}
	KernalYield();
	uiSum = 0;
	for (i = 0; i < sizeof(auiDeep); i++)
	{
		uiSum = (uint16)(uiSum + auiDeep[i]);
	}
	return (void*)(uint32)uiSum;
}


//////////////////////////////////////////////////////////////////////////
//
// Calls exit(THREADS_EXITED).
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsExit(void* pvArgument)
{
	exit(THREADS_EXITED);
	return pvArgument;
}


//////////////////////////////////////////////////////////////////////////
//
// Takes the lock at pLock (T4): 0 free, 1 taken, 2 taken with threads
// waiting (the second mutex of Drepper's "Futexes Are Tricky").
//
//////////////////////////////////////////////////////////////////////////
static void ThreadsLock(std::atomic<uint16>* pLock)
{
	uint16	uiOld;

	uiOld = 0;
	if (pLock->compare_exchange_strong(uiOld, 1))
	{
		return;
	}
	if (uiOld != 2)
	{
		uiOld = pLock->exchange(2);
	}
	while (uiOld != 0)
	{
		guiThreadsWaits++;
		KernalWaitOnAddress((volatile uint16*)pLock, 2, KERNAL_WAIT_FOREVER);
		uiOld = pLock->exchange(2);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Lets go of the lock at pLock, waking a waiter if there may be one.
//
//////////////////////////////////////////////////////////////////////////
static void ThreadsUnlock(std::atomic<uint16>* pLock)
{
	if (pLock->fetch_sub(1) != 1)
	{
		pLock->store(0);
		KernalWakeAddress((volatile uint16*)pLock, 1);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Counts THREADS_LOCK_ROUNDS times under gpThreadsLock, giving way while
// it holds it, so the others find it taken: returns its argument.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsCount(void* pvArgument)
{
	uint16	uiCount;
	uint16	i;

	for (i = 0; i < THREADS_LOCK_ROUNDS; i++)
	{
		ThreadsLock(gpThreadsLock);
		uiCount = *gpuiThreadsCount;
		KernalYield();
		*gpuiThreadsCount = (uint16)(uiCount + 1);
		ThreadsUnlock(gpThreadsLock);
	}
	return pvArgument;
}


//////////////////////////////////////////////////////////////////////////
//
// Waits on the word its argument points at while it holds 5: returns
// what the wait returned.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsWaiter(void* pvArgument)
{
	return (void*)(uint32)KernalWaitOnAddress((volatile uint16*)pvArgument, 5, KERNAL_WAIT_FOREVER);
}


//////////////////////////////////////////////////////////////////////////
//
// Takes THREADS_HEAP_SIZE bytes of the heap, which grows, and writes a
// pattern in them: returns them.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsAllocate(void* pvArgument)
{
	uint8*	puiBlock;
	uint32	ui;

	puiBlock = (uint8*)malloc32(THREADS_HEAP_SIZE);
	if (puiBlock != NULL)
	{
		for (ui = 0; ui < THREADS_HEAP_SIZE; ui++)
		{
			puiBlock[ui] = (uint8)(ui * 7);
		}
	}
	return puiBlock;
}


//////////////////////////////////////////////////////////////////////////
//
// Shares a bank at THREADS_SHARED_BANK and writes $1234 in its sixth word:
// returns its ID, NULL if it couldn't.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsShare(void* pvArgument)
{
	uint8	uiShared;

	uiShared = 0;
	if (KernalShareBanks((void*)THREADS_SHARED_BANK, 1, &uiShared) != KERNAL_RESULT_SUCCESS)
	{
		return NULL;
	}
	((volatile uint16*)THREADS_SHARED_BANK)[5] = 0x1234;
	return (void*)(uint32)uiShared;
}


//////////////////////////////////////////////////////////////////////////
//
// Counts in gauiThreadsCounts[0] until guiThreadsGo, without a kernal
// call.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsSpinUntilGo(void* pvArgument)
{
	while (!guiThreadsGo)
	{
		gauiThreadsCounts[0]++;
	}
	return pvArgument;
}


//////////////////////////////////////////////////////////////////////////
//
// Spins for uiTicks from uiStart, mostly in user code.
//
//////////////////////////////////////////////////////////////////////////
static void ThreadsSpinTicks(uint32 uiStart, uint32 uiTicks)
{
	volatile uint16	uiStep;

	while (KernalGetTicks() - uiStart < uiTicks)
	{
		for (uiStep = 0; uiStep < THREADS_SPIN_STEPS; uiStep++)
		{
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// How far another thread (ThreadsSpinUntilGo) counted while this one spun
// for uiTicks with I set, from the start of a turn (it gives way first).
//
//////////////////////////////////////////////////////////////////////////
static uint16 ThreadsHeld(uint32 uiTicks)
{
	uint32	uiStart;
	uint16	uiBefore;

	KernalYield();
	ThreadsInterruptsOff();
	uiStart = KernalGetTicks();
	uiBefore = gauiThreadsCounts[0];
	ThreadsSpinTicks(uiStart, uiTicks);
	uiBefore = (uint16)(gauiThreadsCounts[0] - uiBefore);
	ThreadsInterruptsOn();
	return uiBefore;
}


//////////////////////////////////////////////////////////////////////////
//
// How far another thread (ThreadsSpinUntilGo) counted while this one spun
// for uiTicks with I set, straight after a kernal call (a file written)
// that ran on past two turns: the turn is long over, but the ticks are
// counted from the first that finds I set.  0xFFFF if the call didn't run
// that long without giving way.
//
//////////////////////////////////////////////////////////////////////////
static uint16 ThreadsHeldAfterCall(uint32 uiTicks)
{
	uint32	uiStart;
	uint16	uiBefore;
	uint16	uiResult;

	KernalYield();
	ThreadsInterruptsOff();
	uiBefore = gauiThreadsCounts[0];
	uiStart = KernalGetTicks();
	uiResult = KernalFileWrite(THREADS_LONG_PATH, gauiThreadsLong, THREADS_LONG_SIZE);
	if ((uiResult != KERNAL_RESULT_SUCCESS) || (KernalGetTicks() - uiStart < 2 * KERNAL_PROGRAM_TURN_TICKS) || (gauiThreadsCounts[0] != uiBefore))
	{
		ThreadsInterruptsOn();
		return 0xFFFF;
	}
	ThreadsSpinTicks(KernalGetTicks(), uiTicks);
	uiBefore = (uint16)(gauiThreadsCounts[0] - uiBefore);
	ThreadsInterruptsOn();
	return uiBefore;
}


//////////////////////////////////////////////////////////////////////////
//
// THREADS_LOCKERS threads counting under the lock at pLock into the word
// at puiCount: the total exact, the lock free after, and threads waited
// for it.
//
//////////////////////////////////////////////////////////////////////////
static int ThreadsCountUnder(std::atomic<uint16>* pLock, volatile uint16* puiCount)
{
	uint16	auiThreads[THREADS_LOCKERS];
	uint16	i;
	void*	pvResult;

	pLock->store(0);
	*puiCount = 0;
	guiThreadsWaits = 0;
	gpThreadsLock = pLock;
	gpuiThreadsCount = puiCount;
	for (i = 0; i < THREADS_LOCKERS; i++)
	{
		THREADS_CHECK(KernalStartThread(ThreadsCount, (void*)(uint32)i, THREADS_SMALL_STACK, &auiThreads[i]) == KERNAL_RESULT_SUCCESS);
	}
	for (i = 0; i < THREADS_LOCKERS; i++)
	{
		pvResult = NULL;
		THREADS_CHECK(KernalWaitForThread(auiThreads[i], KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
		THREADS_CHECK((uint32)pvResult == i);
	}
	THREADS_CHECK(*puiCount == THREADS_LOCKERS * THREADS_LOCK_ROUNDS);
	THREADS_CHECK(pLock->load() == 0);
	THREADS_CHECK(guiThreadsWaits != 0);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// How many threads can be started now: spinners started until no more
// can be (KERNAL_RESULT_NO_PROCESS), let run until each has counted, then
// stopped and waited for, each giving back its argument.  0 if anything
// goes wrong.
//
//////////////////////////////////////////////////////////////////////////
static uint16 ThreadsFreeSlots(void)
{
	uint16	auiThreads[THREADS_SLOTS + 1];
	uint16	uiCount;
	uint16	uiResult;
	uint16	i;
	void*	pvResult;
	bool	bCounted;

	guiThreadsGo = 0;
	memset((void*)gauiThreadsCounts, 0, sizeof(gauiThreadsCounts));
	for (uiCount = 0; uiCount <= THREADS_SLOTS; uiCount++)
	{
		uiResult = KernalStartThread(ThreadsSpin, (void*)(uint32)uiCount, THREADS_SMALL_STACK, &auiThreads[uiCount]);
		if (uiResult == KERNAL_RESULT_NO_PROCESS)
		{
			break;
		}
		if (uiResult != KERNAL_RESULT_SUCCESS)
		{
			return 0;
		}
	}
	do
	{
		KernalYield();
		bCounted = true;
		for (i = 0; i < uiCount; i++)
		{
			bCounted &= gauiThreadsCounts[i] != 0;
		}
	}
	while (!bCounted);
	guiThreadsGo = 1;
	for (i = 0; i < uiCount; i++)
	{
		pvResult = NULL;
		if ((KernalWaitForThread(auiThreads[i], KERNAL_WAIT_FOREVER, &pvResult) != KERNAL_RESULT_SUCCESS) || ((uint32)pvResult != i))
		{
			return 0;
		}
	}
	return uiCount;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs a copy of itself doing uiMode and waits for it: its exit code in
// *puiExitCode, KernalExecute's result returned.
//
//////////////////////////////////////////////////////////////////////////
static uint16 ThreadsRun(uint16 uiMode, uint16* puiExitCode)
{
	KernalNumberArguments(uiMode, gszArguments);
	*puiExitCode = 0;
	return KernalExecute(THREADS_PATH, gszArguments, puiExitCode);
}


//////////////////////////////////////////////////////////////////////////
//
// Starting, waiting for and ending threads, and their stacks.
//
//////////////////////////////////////////////////////////////////////////
static int ThreadsBasics(void)
{
	uint16	uiThread;
	uint16	uiOther;
	uint16	uiLocal;
	void*	pvResult;

	//A result.
	THREADS_CHECK(KernalStartThread(ThreadsAdd, (void*)41, 0, &uiThread) == KERNAL_RESULT_SUCCESS);
	pvResult = NULL;
	THREADS_CHECK(KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK((uint32)pvResult == 42);
	THREADS_CHECK(KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_NOT_CHILD);

	//Main's local through a pointer; the thread's own local lower in bank 0, in its own stack; its ID its own, its
	//program main's.
	uiLocal = 7;
	gpvThreadsLocal = NULL;
	THREADS_CHECK(KernalStartThread(ThreadsWrite, &uiLocal, 0, &uiThread) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(uiLocal == 1007);
	THREADS_CHECK((uint32)pvResult == uiThread);
	THREADS_CHECK(uiThread != KernalThreadID());
	THREADS_CHECK(KernalThreadID() == (uint8)KernalProgramID());
	THREADS_CHECK(guiThreadsProgram == KernalProgramID());
	THREADS_CHECK(gpvThreadsLocal != NULL);
	THREADS_CHECK((uint32)gpvThreadsLocal < (uint32)&uiLocal);

	//Not threads to wait for: main, the caller, a slot no one has.  Main isn't a thread to end.
	THREADS_CHECK(KernalWaitForThread((uint8)KernalProgramID(), 1, &pvResult) == KERNAL_RESULT_NOT_CHILD);
	THREADS_CHECK(KernalWaitForThread(KernalThreadID(), 1, &pvResult) == KERNAL_RESULT_NOT_CHILD);
	THREADS_CHECK(KernalWaitForThread(0x10, 1, &pvResult) == KERNAL_RESULT_NOT_CHILD);
	THREADS_CHECK(KernalEndThread(NULL) == KERNAL_RESULT_NOT_FOUND);

	//Ended by KernalEndThread.
	THREADS_CHECK(KernalStartThread(ThreadsEnd, NULL, 0, &uiThread) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK((uint32)pvResult == 99);

	//A wait that times out, then one that doesn't.
	guiThreadsGo = 0;
	THREADS_CHECK(KernalStartThread(ThreadsSpin, (void*)3, THREADS_SMALL_STACK, &uiThread) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalWaitForThread(uiThread, 3, &pvResult) == KERNAL_RESULT_RUNNING);
	guiThreadsGo = 1;
	THREADS_CHECK(KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK((uint32)pvResult == 3);

	//Let go: not waited for, and its slot comes back as it ends.
	THREADS_CHECK(KernalStartThread(ThreadsAdd, NULL, 0, &uiThread) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalLetGoThread(uiThread) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalWaitForThread(uiThread, 1, &pvResult) == KERNAL_RESULT_NOT_CHILD);
	THREADS_CHECK(KernalLetGoThread(uiThread) == KERNAL_RESULT_NOT_CHILD);
	KernalSleep(2);
	THREADS_CHECK(ThreadsFreeSlots() == THREADS_SLOTS);

	//Stacks: too big for bank 0; one big one, then no room for another that main's stack would need.
	THREADS_CHECK(KernalStartThread(ThreadsAdd, NULL, 0xEF00, &uiThread) == KERNAL_RESULT_NO_MEMORY);
	guiThreadsGo = 0;
	THREADS_CHECK(KernalStartThread(ThreadsSpin, (void*)5, 0xD000, &uiThread) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalStartThread(ThreadsAdd, NULL, 0x1E00, &uiOther) == KERNAL_RESULT_NO_MEMORY);
	guiThreadsGo = 1;
	THREADS_CHECK(KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK((uint32)pvResult == 5);
	THREADS_CHECK(KernalStartThread(ThreadsAdd, (void*)8, 0x1E00, &uiOther) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalWaitForThread(uiOther, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK((uint32)pvResult == 9);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Waiting on a word and a lock on it (T4), in other memory and in low
// banks; the heap and shared memory one thread maps seen by another; and
// I set holding off the timer's turns for up to a whole turn more (T5).
//
//////////////////////////////////////////////////////////////////////////
static int ThreadsShared(void)
{
	std::atomic<uint16>	cLock;
	volatile uint16		uiCount;
	volatile uint16		uiWord;
	uint16				uiThread;
	uint16				uiExitCode;
	uint32				ui;
	void*				pvResult;
	uint8*				puiBlock;
	int					iLine;
	int					i;

	//A word that doesn't hold the value; one that does, until the time runs out; no one to wake; not the program's.
	uiWord = 5;
	THREADS_CHECK(KernalWaitOnAddress(&uiWord, 6, KERNAL_WAIT_FOREVER) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalWaitOnAddress(&uiWord, 5, 3) == KERNAL_RESULT_RUNNING);
	THREADS_CHECK(KernalWakeAddress(&uiWord, 1) == 0);
	THREADS_CHECK(KernalWaitOnAddress(NULL, 0, 1) == KERNAL_RESULT_BAD_ADDRESS);

	//Woken by another thread: main's local, which the waiter has a pointer to.
	THREADS_CHECK(KernalStartThread(ThreadsWaiter, (void*)&uiWord, THREADS_SMALL_STACK, &uiThread) == KERNAL_RESULT_SUCCESS);
	for (i = 0; (i < 100) && (KernalWakeAddress(&uiWord, 1) == 0); i++)
	{
		KernalSleep(1);
	}
	THREADS_CHECK(i < 100);
	THREADS_CHECK(KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK((uint32)pvResult == KERNAL_RESULT_SUCCESS);

	//The lock, on main's stack, and in low banks (a child).
	iLine = ThreadsCountUnder(&cLock, &uiCount);
	if (iLine != 0)
	{
		return iLine;
	}
	THREADS_CHECK(ThreadsRun(THREADS_LOW, &uiExitCode) == KERNAL_RESULT_EXITED);
	THREADS_CHECK(uiExitCode == 0);

	//The heap grown by a thread.
	THREADS_CHECK(KernalStartThread(ThreadsAllocate, NULL, 0, &uiThread) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	puiBlock = (uint8*)pvResult;
	THREADS_CHECK(puiBlock != NULL);
	for (ui = 0; ui < THREADS_HEAP_SIZE; ui += 0x101)
	{
		THREADS_CHECK(puiBlock[ui] == (uint8)(ui * 7));
	}
	free(puiBlock);

	//Shared memory a thread maps.
	THREADS_CHECK(KernalStartThread(ThreadsShare, NULL, 0, &uiThread) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(pvResult != NULL);
	THREADS_CHECK(((volatile uint16*)THREADS_SHARED_BANK)[5] == 0x1234);
	THREADS_CHECK(KernalUnmapShared((void*)THREADS_SHARED_BANK) == KERNAL_RESULT_SUCCESS);

	//I set: 3 and 7 ticks from a turn's start aren't switched away from, though a turn is 5; 20 are.  3 straight after
	//a kernal call that ran on past two turns aren't either; 20 are.
	guiThreadsGo = 0;
	gauiThreadsCounts[0] = 0;
	THREADS_CHECK(KernalStartThread(ThreadsSpinUntilGo, NULL, THREADS_SMALL_STACK, &uiThread) == KERNAL_RESULT_SUCCESS);
	KernalSleep(2);
	THREADS_CHECK(gauiThreadsCounts[0] != 0);
	THREADS_CHECK(ThreadsHeld(3) == 0);
	THREADS_CHECK(ThreadsHeld(2 * KERNAL_PROGRAM_TURN_TICKS - 3) == 0);
	THREADS_CHECK(ThreadsHeld(20) != 0);
	THREADS_CHECK(ThreadsHeldAfterCall(3) == 0);
	THREADS_CHECK(ThreadsHeldAfterCall(20) != 0);
	THREADS_CHECK(KernalFileDelete(THREADS_LONG_PATH) == KERNAL_RESULT_SUCCESS);
	guiThreadsGo = 1;
	THREADS_CHECK(KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The low bank run (THREADS_LOW): heap taken until the kernal gives low
// banks, then the lock's word and the count in them.
//
//////////////////////////////////////////////////////////////////////////
static int ThreadsLowLock(void)
{
	SKernalMemoryInfo	sInfo;
	uint8*				puiLow;
	uint16				uiFreeLow;
	int					iSteps;

	THREADS_CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
	uiFreeLow = sInfo.uiFreeLowBanks;
	THREADS_CHECK(uiFreeLow != 0);
	for (iSteps = 0; iSteps < THREADS_LOW_STEPS; iSteps++)
	{
		THREADS_CHECK(malloc32(THREADS_LOW_STEP) != NULL);
		THREADS_CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
		if (sInfo.uiFreeLowBanks < uiFreeLow)
		{
			break;
		}
	}
	THREADS_CHECK(iSteps < THREADS_LOW_STEPS);
	puiLow = (uint8*)malloc32(THREADS_LOW_STEP);
	THREADS_CHECK(puiLow != NULL);
	THREADS_CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(sInfo.uiFreeBanks <= 1);
	return ThreadsCountUnder((std::atomic<uint16>*)puiLow, (volatile uint16*)(puiLow + sizeof(uint16)));
}


//////////////////////////////////////////////////////////////////////////
//
// A block-scope thread_local: 11 the first time a thread calls it, then
// 12, each thread's own.
//
//////////////////////////////////////////////////////////////////////////
static uint16 ThreadsLocalCount(void)
{
	thread_local uint16	uiCount = 10;

	uiCount++;
	return uiCount;
}


//////////////////////////////////////////////////////////////////////////
//
// Starts with its own thread_local objects as they were made, then writes
// them from its argument and yields to the other thread doing the same,
// twenty times, finding its own each time.  Returns its last value, the
// one with argument 200 by KernalEndThread; any other result is the step
// that failed.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsLocals(void* pvArgument)
{
	uint16	uiMine;
	uint16	i;

	uiMine = (uint16)(uint32)pvArgument;
	if ((gtuiThreadsValue != 4) || (gtsThreadsLocal.uiValue != 6))
	{
		return (void*)1;
	}
	if (ThreadsLocalCount() != 11)
	{
		return (void*)2;
	}
	for (i = 0; i < 20; i++)
	{
		gtuiThreadsValue = (uint16)(uiMine + i);
		gtsThreadsLocal.uiValue = (uint16)(uiMine + 2 * i);
		KernalYield();
		if ((gtuiThreadsValue != uiMine + i) || (gtsThreadsLocal.uiValue != uiMine + 2 * i))
		{
			return (void*)3;
		}
	}
	if (ThreadsLocalCount() != 12)
	{
		return (void*)4;
	}
	if (uiMine == 200)
	{
		KernalEndThread((void*)(uint32)gtuiThreadsValue);
	}
	return (void*)(uint32)gtuiThreadsValue;
}


//////////////////////////////////////////////////////////////////////////
//
// Each thread's thread_local objects (T6): two threads find their own,
// made as they start and destroyed as they end, by returning and by
// KernalEndThread (as every thread before them was), and main's are left
// as main left them.
//
//////////////////////////////////////////////////////////////////////////
static int ThreadsThreadLocals(void)
{
	uint16	auiThreads[2];
	uint16	uiMade;
	void*	pvResult;

	uiMade = guiThreadsMade;
	THREADS_CHECK(uiMade == guiThreadsDestroyed + 1);
	THREADS_CHECK(gtsThreadsLocal.uiValue == 6);
	THREADS_CHECK(ThreadsLocalCount() == 11);
	gtuiThreadsValue = 9;
	gtsThreadsLocal.uiValue = 8;
	THREADS_CHECK(KernalStartThread(ThreadsLocals, (void*)100, 0, &auiThreads[0]) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalStartThread(ThreadsLocals, (void*)200, THREADS_SMALL_STACK, &auiThreads[1]) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalWaitForThread(auiThreads[0], KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK((uint32)pvResult == 119);
	THREADS_CHECK(KernalWaitForThread(auiThreads[1], KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK((uint32)pvResult == 219);
	THREADS_CHECK(guiThreadsMade == uiMade + 2);
	THREADS_CHECK(guiThreadsDestroyed == uiMade + 1);
	THREADS_CHECK((gtuiThreadsValue == 9) && (gtsThreadsLocal.uiValue == 8));
	THREADS_CHECK(ThreadsLocalCount() == 12);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The slow static local's value: the first thread to reach it makes it,
// sleeping as it does; another waits until it is made.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsSlowValue(void* pvArgument)
{
	static SThreadsSlow	sSlow;

	return (void*)(uint32)sSlow.uiValue;
}


//////////////////////////////////////////////////////////////////////////
//
// A static local's guard shared by threads (T7, the compiler's
// CCPPTarget::HasSharedGuard): two threads reach it, the second while the
// first sleeps in its constructor; it is made once and both get its value.
//
//////////////////////////////////////////////////////////////////////////
static int ThreadsStaticLocals(void)
{
	uint16	auiThreads[2];
	void*	pvResult;

	THREADS_CHECK(KernalStartThread(ThreadsSlowValue, NULL, 0, &auiThreads[0]) == KERNAL_RESULT_SUCCESS);
	KernalSleep(1);
	THREADS_CHECK(guiThreadsSlowMade == 1);
	THREADS_CHECK(KernalStartThread(ThreadsSlowValue, NULL, 0, &auiThreads[1]) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalWaitForThread(auiThreads[0], KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK((uint32)pvResult == 42);
	THREADS_CHECK(KernalWaitForThread(auiThreads[1], KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK((uint32)pvResult == 42);
	THREADS_CHECK(guiThreadsSlowMade == 1);
	THREADS_CHECK((uint32)ThreadsSlowValue(NULL) == 42);
	THREADS_CHECK(guiThreadsSlowMade == 1);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Sets errno to its argument, yields so that the others run and set
// theirs, then returns what errno holds: its own still (D1).
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsErrno(void* pvArgument)
{
	int	i;

	errno = (int)(uint32)pvArgument;
	for (i = 0; i < 4; i++)
	{
		KernalYield();
	}
	return (void*)(uint32)errno;
}


#define THREADS_MALLOC_ROUNDS	200

//Yields as it is destroyed: while an exception leaves its block, so that another thread runs with it in flight.
struct SThreadsYielder
{
	~SThreadsYielder() { KernalYield(); }
};


//////////////////////////////////////////////////////////////////////////
//
// Throws its argument and catches it, again and again, yielding while
// each is in flight (SThreadsYielder) and while it is handled, so that
// another thread's exceptions are thrown and caught at the same time:
// how many were caught with the value thrown and no exception of this
// thread's in flight (D1).  Shared, the exceptions' state mixes the two.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsExceptions(void* pvArgument)
{
	uint16	uiCaught;
	uint16	i;

	uiCaught = 0;
	for (i = 0; i < 20; i++)
	{
		try
		{
			SThreadsYielder	sYielder;

			KernalYield();
			throw (int)((uint32)pvArgument + i);	//An int: uint16 is unsigned int, and int + unsigned int is unsigned.
		}
		catch (int iThrown)
		{
			KernalYield();
			if ((iThrown == (int)((uint32)pvArgument + i)) && !std::uncaught_exception())
			{
				uiCaught++;
			}
		}
	}
	return (void*)(uint32)uiCaught;
}


//////////////////////////////////////////////////////////////////////////
//
// Mallocs blocks of sizes its argument picks, fills each with a byte of
// its own, then checks and frees them, many times over: how many blocks
// were found as they were filled (D1).  Four run at once, switched by the
// timer's turns, mostly in malloc and free (the blocks are small); without
// the heap's lock two are given the same block, or the heap is broken.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsMalloc(void* pvArgument)
{
	uint8*	apuiBlocks[8];
	uint16	uiGood;
	uint16	uiByte;
	uint16	uiSize;
	uint16	uiRound;
	uint16	i;
	uint16	j;

	uiGood = 0;
	uiByte = (uint16)(uint32)pvArgument;
	for (uiRound = 0; uiRound < THREADS_MALLOC_ROUNDS; uiRound++)
	{
		for (i = 0; i < 8; i++)
		{
			uiSize = (uint16)(4 + ((uiByte * 37 + i * 53 + uiRound * 11) & 0x1F));
			apuiBlocks[i] = (uint8*)malloc(uiSize);
			if (apuiBlocks[i])
			{
				memset(apuiBlocks[i], uiByte, uiSize);
			}
		}
		for (i = 0; i < 8; i++)
		{
			if (apuiBlocks[i])
			{
				uiSize = (uint16)(4 + ((uiByte * 37 + i * 53 + uiRound * 11) & 0x1F));
				for (j = 0; j < uiSize; j++)
				{
					if (apuiBlocks[i][j] != uiByte)
					{
						break;
					}
				}
				if (j == uiSize)
				{
					uiGood++;
				}
				free(apuiBlocks[i]);
			}
		}
	}
	return (void*)(uint32)uiGood;
}


#define THREADS_COPY_ROUNDS	6
#define THREADS_COPY_SIZE	0x8000
#define THREADS_COPY_STEP	7		//Every seventh byte is looked at: a move gone wrong is 256 bytes or more.
#define THREADS_COPY_SHORT	4000	//Short copies: most of a short copy's time is outside its move, writing the banks.


//////////////////////////////////////////////////////////////////////////
//
// Whether every THREADS_COPY_STEP'th of the THREADS_COPY_SIZE bytes at
// puiBlock is what ThreadsCopy put in its source (uiByte 0) or uiByte.
//
//////////////////////////////////////////////////////////////////////////
static bool ThreadsCopied(uint8* puiBlock, uint16 uiSeed, uint16 uiByte)
{
	uint32	ui;

	for (ui = 0; ui < THREADS_COPY_SIZE; ui += THREADS_COPY_STEP)
	{
		if (puiBlock[ui] != ((uiByte == 0) ? (uint8)(uiSeed + ui * 3) : (uint8)uiByte))
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Copies a block from a bank of its own to another with memcpy or
// memmove32 and sets the copy with memset, many times over, then makes
// THREADS_COPY_SHORT short copies: how many long copies and sets were found
// right, and one more if every short copy was.  The moves write their banks
// into their own code (the mvn's and mvp's operand), which the threads
// share: unless a move holds I set from that write to its end, a thread
// switched away in between goes on between another thread's banks.  Four
// run at once.  The long copies are mostly in their moves when the timer
// switches; the short ones, most of them between the write and the move,
// are what found it (E2's StandardLib tests copy small blocks all the time).
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsCopy(void* pvArgument)
{
	uint8*	puiBlock;
	uint8*	puiSource;
	uint8*	puiDestination;
	uint16	uiSeed;
	uint16	uiGood;
	uint16	uiRound;
	uint16	uiBad;
	uint16	uiOffset;
	uint16	uiSize;
	uint16	uiLast;
	uint32	ui;

	uiSeed = (uint16)(uint32)pvArgument;
	puiBlock = (uint8*)malloc32(0x20000);	//More than a bank: whole banks of its own (ThreadsAllocate).
	if (puiBlock == NULL)
	{
		return NULL;
	}
	puiSource = puiBlock;
	puiDestination = puiBlock + 0x10000;	//Another bank.
	for (ui = 0; ui < THREADS_COPY_SIZE; ui++)
	{
		puiSource[ui] = (uint8)(uiSeed + ui * 3);
	}

	uiGood = 0;
	for (uiRound = 0; uiRound < THREADS_COPY_ROUNDS; uiRound++)
	{
		if (uiRound & 1)
		{
			memmove32(puiDestination, puiSource, THREADS_COPY_SIZE);
		}
		else
		{
			memcpy(puiDestination, puiSource, THREADS_COPY_SIZE);
		}
		if (ThreadsCopied(puiDestination, uiSeed, 0))
		{
			uiGood++;
		}
		memset(puiDestination, uiSeed, THREADS_COPY_SIZE);
		if (ThreadsCopied(puiDestination, uiSeed, uiSeed))
		{
			uiGood++;
		}
	}

	//Each short copy's ends are looked at and then spoilt, so the next copy there must write them again.
	uiBad = 0;
	for (ui = 0; ui < THREADS_COPY_SHORT; ui++)
	{
		uiOffset = (uint16)((ui * 97) & 0x3FFF);
		uiSize = (uint16)(8 + (ui & 31));
		uiLast = uiOffset + uiSize - 1;
		memcpy(puiDestination + uiOffset, puiSource + uiOffset, uiSize);
		if ((puiDestination[uiOffset] != puiSource[uiOffset]) || (puiDestination[uiLast] != puiSource[uiLast]))
		{
			uiBad++;
		}
		puiDestination[uiOffset] = (uint8)~puiSource[uiOffset];
		puiDestination[uiLast] = (uint8)~puiSource[uiLast];
	}
	if (uiBad == 0)
	{
		uiGood++;
	}
	free(puiBlock);
	return (void*)(uint32)uiGood;
}


//////////////////////////////////////////////////////////////////////////
//
// Libc65 in a program with threads (D1): errno is each thread's own, each
// thread's exceptions are its own while another's are thrown and caught,
// and four threads malloc and free at once, and copy and set blocks.
//
//////////////////////////////////////////////////////////////////////////
static int ThreadsLibc65(void)
{
	uint16	auiThreads[4];
	void*	pvResult;
	uint16	i;

	errno = 77;
	for (i = 0; i < 3; i++)
	{
		THREADS_CHECK(KernalStartThread(ThreadsErrno, (void*)(uint32)(i + 1), 0, &auiThreads[i]) == KERNAL_RESULT_SUCCESS);
	}
	for (i = 0; i < 3; i++)
	{
		THREADS_CHECK(KernalWaitForThread(auiThreads[i], KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
		THREADS_CHECK((uint32)pvResult == (uint32)(i + 1));
	}
	THREADS_CHECK(errno == 77);

	for (i = 0; i < 2; i++)
	{
		THREADS_CHECK(KernalStartThread(ThreadsExceptions, (void*)(uint32)(i * 1000), 0, &auiThreads[i]) == KERNAL_RESULT_SUCCESS);
	}
	for (i = 0; i < 2; i++)
	{
		THREADS_CHECK(KernalWaitForThread(auiThreads[i], KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
		THREADS_CHECK((uint32)pvResult == 20);
	}
	THREADS_CHECK(!std::uncaught_exception());

	for (i = 0; i < 4; i++)
	{
		THREADS_CHECK(KernalStartThread(ThreadsMalloc, (void*)(uint32)(0x31 + i), 0x1000, &auiThreads[i]) == KERNAL_RESULT_SUCCESS);	//Four of 16KB don't fit in bank 0.
	}
	for (i = 0; i < 4; i++)
	{
		THREADS_CHECK(KernalWaitForThread(auiThreads[i], KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
		THREADS_CHECK((uint32)pvResult == THREADS_MALLOC_ROUNDS * 8);
	}

	for (i = 0; i < 4; i++)
	{
		THREADS_CHECK(KernalStartThread(ThreadsCopy, (void*)(uint32)(0x41 + i), 0x1000, &auiThreads[i]) == KERNAL_RESULT_SUCCESS);
	}
	for (i = 0; i < 4; i++)
	{
		THREADS_CHECK(KernalWaitForThread(auiThreads[i], KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
		THREADS_CHECK((uint32)pvResult == THREADS_COPY_ROUNDS * 2 + 1);
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Ordinary Libc65 work: formats, mallocs and frees, throws and catches.
// Not inlined, so its frames are below ThreadsStackUse's.
//
//////////////////////////////////////////////////////////////////////////
static __attribute__((noinline)) uint16 ThreadsLibraryWork(uint16 uiSeed)
{
	char	szText[64];
	char*	pszCopy;
	uint16	uiResult;

	snprintf(szText, sizeof(szText), "Thread %u: %ld, %s", (unsigned)uiSeed, (long)uiSeed * 1000L, "words");
	pszCopy = (char*)malloc(strlen(szText) + 1);
	if (pszCopy == NULL)
	{
		return 0;
	}
	strcpy(pszCopy, szText);
	uiResult = (uint16)strlen(pszCopy);
	free(pszCopy);
	try
	{
		throw (int)uiResult;
	}
	catch (int iThrown)
	{
		uiResult = (uint16)iThrown;
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The bytes of its stack a thread doing ThreadsLibraryWork used, below
// this frame: the stack below is painted first and read back after, the
// painting stopping 256 bytes short of THREADS_MEASURED_STACK for the
// frames above (Q13: the stack measure E1 used, kept as a check).  The
// painted span used to its end returns it all: too deep to measure.
//
//////////////////////////////////////////////////////////////////////////
static void* ThreadsStackUse(void* pvArgument)
{
	volatile uint8	auiTop[2];
	volatile uint8*	puiBottom;
	volatile uint8*	puiByte;

	puiBottom = auiTop - (THREADS_MEASURED_STACK - 256);
	for (puiByte = puiBottom; puiByte < auiTop - 64; puiByte++)
	{
		*puiByte = THREADS_STACK_PAINT;
	}
	if (ThreadsLibraryWork((uint16)(uint32)pvArgument) == 0)
	{
		return NULL;
	}
	for (puiByte = puiBottom; (puiByte < auiTop - 64) && (*puiByte == THREADS_STACK_PAINT); puiByte++)
	{
	}
	return (void*)(uint32)(auiTop - puiByte);
}


//////////////////////////////////////////////////////////////////////////
//
// A thread on THREADS_MEASURED_STACK doing ordinary Libc65 work stays
// well within it: some use, and none of the last 512 painted bytes.
//
//////////////////////////////////////////////////////////////////////////
static int ThreadsStackUses(void)
{
	uint16	uiThread;
	void*	pvResult;
	uint32	uiUsed;

	THREADS_CHECK(KernalStartThread(ThreadsStackUse, (void*)12, THREADS_MEASURED_STACK, &uiThread) == KERNAL_RESULT_SUCCESS);
	THREADS_CHECK(KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult) == KERNAL_RESULT_SUCCESS);
	uiUsed = (uint32)pvResult;
	THREADS_CHECK(uiUsed > 64);
	THREADS_CHECK(uiUsed < THREADS_MEASURED_STACK - 256 - 512);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Programs with threads ending: by a thread's overflow, main's return,
// their parent and a thread's exit.  Each leaves every slot free.
//
//////////////////////////////////////////////////////////////////////////
static int ThreadsEnding(void)
{
	uint16	uiProgram;
	uint16	uiExitCode;

	THREADS_CHECK(ThreadsRun(THREADS_OVERFLOW, &uiExitCode) == KERNAL_RESULT_STACK_OVERFLOW);
	THREADS_CHECK(uiExitCode == 0);
	THREADS_CHECK(ThreadsFreeSlots() == THREADS_SLOTS);

	THREADS_CHECK(ThreadsRun(THREADS_RETURN, &uiExitCode) == KERNAL_RESULT_EXITED);
	THREADS_CHECK(uiExitCode == THREADS_RETURNED);
	THREADS_CHECK(ThreadsFreeSlots() == THREADS_SLOTS);

	KernalNumberArguments(THREADS_ENDED, gszArguments);
	THREADS_CHECK(KernalStartProgram(THREADS_PATH, gszArguments, 0, &uiProgram) == KERNAL_RESULT_SUCCESS);
	KernalSleep(10);
	THREADS_CHECK(KernalEndProgram(uiProgram) == KERNAL_RESULT_SUCCESS);
	uiExitCode = 0;
	THREADS_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
	THREADS_CHECK(uiExitCode == KERNAL_ENDED_EXIT_CODE);
	THREADS_CHECK(ThreadsFreeSlots() == THREADS_SLOTS);

	THREADS_CHECK(ThreadsRun(THREADS_EXIT, &uiExitCode) == KERNAL_RESULT_EXITED);
	THREADS_CHECK(uiExitCode == THREADS_EXITED);
	THREADS_CHECK(ThreadsFreeSlots() == THREADS_SLOTS);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The children's modes.
//
//////////////////////////////////////////////////////////////////////////
static int ThreadsChild(uint16 uiMode)
{
	uint16	uiThread;
	uint16	uiDeep;
	uint16	i;
	void*	pvResult;

	switch (uiMode)
	{
	case THREADS_OVERFLOW:
		THREADS_CHECK(KernalStartThread(ThreadsSleepForEver, NULL, THREADS_SMALL_STACK * 2, &uiThread) == KERNAL_RESULT_SUCCESS);
		THREADS_CHECK(KernalStartThread(ThreadsDeep, NULL, THREADS_SMALL_STACK * 2, &uiDeep) == KERNAL_RESULT_SUCCESS);
		KernalWaitForThread(uiDeep, KERNAL_WAIT_FOREVER, &pvResult);
		return __LINE__;

	case THREADS_RETURN:
		for (i = 0; i < THREADS_SPINNERS; i++)
		{
			THREADS_CHECK(KernalStartThread(ThreadsSpinForEver, NULL, THREADS_SMALL_STACK, &uiThread) == KERNAL_RESULT_SUCCESS);
		}
		THREADS_CHECK(KernalStartThread(ThreadsSleepForEver, NULL, THREADS_SMALL_STACK, &uiThread) == KERNAL_RESULT_SUCCESS);
		KernalSleep(5);
		return THREADS_RETURNED;

	case THREADS_ENDED:
		for (i = 0; i < THREADS_SPINNERS; i++)
		{
			THREADS_CHECK(KernalStartThread(ThreadsSpinForEver, NULL, THREADS_SMALL_STACK, &uiThread) == KERNAL_RESULT_SUCCESS);
		}
		for (;;)
		{
			gauiThreadsCounts[1]++;
		}

	case THREADS_EXIT:
		THREADS_CHECK(KernalStartThread(ThreadsExit, NULL, 0, &uiThread) == KERNAL_RESULT_SUCCESS);
		KernalWaitForThread(uiThread, KERNAL_WAIT_FOREVER, &pvResult);
		return __LINE__;

	case THREADS_LOW:
		return ThreadsLowLock();
	}
	return __LINE__;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(int argc, char** argv)
{
	uint16	uiMode;
	int		iLine;

	uiMode = KernalArgumentNumber(argc, argv);
	if (uiMode != 0)
	{
		return ThreadsChild(uiMode);
	}
	THREADS_CHECK(ThreadsFreeSlots() == THREADS_SLOTS);
	iLine = ThreadsBasics();
	if (iLine != 0)
	{
		return iLine;
	}
	iLine = ThreadsShared();
	if (iLine != 0)
	{
		return iLine;
	}
	iLine = ThreadsThreadLocals();
	if (iLine != 0)
	{
		return iLine;
	}
	iLine = ThreadsStaticLocals();
	if (iLine != 0)
	{
		return iLine;
	}
	iLine = ThreadsLibc65();
	if (iLine != 0)
	{
		return iLine;
	}
	iLine = ThreadsStackUses();
	if (iLine != 0)
	{
		return iLine;
	}
	return ThreadsEnding();
}

//threads.exe, TestHCP65KernalThreads's program (TestHCP65Kernal.cpp): a program's threads (Kernal/ThreadsPlan.txt
//B2).  Run as the start up program (argument 0) it starts threads and checks what the thread calls (HCP65User.h's
//KernalStartThread and the rest) do, and runs copies of itself, which do as their argument says.  It exits with the
//line of the check that failed, 0 if none did.
//  1  A thread whose stack grows past its canary (into another's room) at its next kernal call: the program ends
//     with KERNAL_RESULT_STACK_OVERFLOW.
//  2  Starts threads that spin without kernal calls and one that sleeps, and returns THREADS_RETURNED from main: every
//     thread ends with it.
//  3  Starts threads that spin without kernal calls, and spins in main: ended by its parent (KernalEndProgram).
//  4  A thread calls exit(THREADS_EXITED) while main waits for it: the program ends with that exit code.
#include <stdlib.h>
#include <string.h>
#include "HCP65User.h"


#define THREADS_PATH		"\\threads.exe"
#define THREADS_OVERFLOW	1
#define THREADS_RETURN		2
#define THREADS_ENDED		3
#define THREADS_EXIT		4
#define THREADS_RETURNED	77
#define THREADS_EXITED		55
#define THREADS_SLOTS		12		//Threads that can run beside main when it runs alone: 13 slots, main's one of them.
#define THREADS_SMALL_STACK	512
#define THREADS_SPINNERS	3

#define THREADS_CHECK(bTrue)	if (!(bTrue)) { return __LINE__; }


static volatile uint16	guiThreadsGo;
static volatile uint16	gauiThreadsCounts[THREADS_SLOTS + 1];
static volatile uint16	guiThreadsProgram;
static void* volatile	gpvThreadsLocal;
static char				gszArguments[KERNAL_NUMBER_ARGUMENTS];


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
	return ThreadsEnding();
}

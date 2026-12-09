//multi.exe, TestHCP65KernalMultitask's program (TestHCP65Kernal.cpp): the kernal's scheduler (Kernal/
//MultiprocessingPlan.txt part A).  Run as the start up program (argument 0) it starts copies of itself, which do as
//their argument says, and checks what the program calls (HCP65User.h's KernalStartProgram and the rest) say of them.
//It exits with the line of the check that failed, 0 if none did.  What it writes to the console (the UART's TTL port)
//is read back by the test: its own lines and the shared child's, not the background child's.
//  1  Spins forever without a kernal call: only the timer's turns let others run, and it ends only when ended.
//  2  Sleeps for MULTI_SLEEP_TICKS, then exits with MULTI_SLEPT.
//  3  Starts a spinner (1) and exits with its ID: the spinner outlives it, the kernal's after (its parent 0).
//  4  Writes a line to the console in the background, which is dropped, and exits with 4.
//  5  Writes a line to the console in the background, started to share it, and exits with 5.
#include <stdio.h>
#include <string.h>
#include "HCP65User.h"


#define MULTI_PATH			"\\multi.exe"
#define MULTI_SPIN			1
#define MULTI_SLEEP			2
#define MULTI_ORPHAN		3
#define MULTI_HIDDEN		4
#define MULTI_SHARED		5
#define MULTI_SLEEP_TICKS	20
#define MULTI_SLEPT			42
#define MULTI_PROGRAMS		13		//Programs that can run at once.

#define MULTI_CHECK(bTrue)	if (!(bTrue)) { return __LINE__; }


static volatile uint16	guiMultiSpun;


//////////////////////////////////////////////////////////////////////////
//
// The program after uiAfter (KernalNextProgram), into *psInfo: false
// after the last.
//
//////////////////////////////////////////////////////////////////////////
static bool MultiNext(uint8 uiAfter, SKernalProgramInfo* psInfo)
{
	memset(psInfo, 0, sizeof(SKernalProgramInfo));
	return KernalNextProgram(uiAfter, psInfo) == KERNAL_RESULT_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Ends uiProgram, a child, and waits for it: true if it was ended.
//
//////////////////////////////////////////////////////////////////////////
static bool MultiEnd(uint8 uiProgram)
{
	uint16	uiExitCode;

	if (KernalEndProgram(uiProgram) != KERNAL_RESULT_SUCCESS)
	{
		return false;
	}
	uiExitCode = 0;
	return (KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED) && (uiExitCode == KERNAL_ENDED_EXIT_CODE);
}


//////////////////////////////////////////////////////////////////////////
//
// Two spinners run with the start up program, which still gets its turns;
// it lists them, and ends them.
//
//////////////////////////////////////////////////////////////////////////
static int MultiSpinners(void)
{
	SKernalProgramInfo	sInfo;
	uint8				uiFirst;
	uint8				uiSecond;
	uint16				uiExitCode;

	MULTI_CHECK(KernalProgramID() == 0xFF);
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, MULTI_SPIN, 0, &uiFirst) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, MULTI_SPIN, 0, &uiSecond) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(uiFirst == 0xFE);
	MULTI_CHECK(uiSecond == 0xFD);

	//Waiting ten ticks for one that never ends: this program runs again while they spin.
	uiExitCode = 1;
	MULTI_CHECK(KernalWaitForProgram(uiFirst, 10, &uiExitCode) == KERNAL_RESULT_RUNNING);

	MULTI_CHECK(MultiNext(0, &sInfo));
	MULTI_CHECK((sInfo.uiProgram == 0xFF) && (sInfo.uiParent == 0) && sInfo.bConsole);
	MULTI_CHECK(strcmp(sInfo.szPath, MULTI_PATH) == 0);
	MULTI_CHECK(MultiNext(0xFF, &sInfo));
	MULTI_CHECK((sInfo.uiProgram == uiFirst) && (sInfo.uiParent == 0xFF) && !sInfo.bConsole);
	MULTI_CHECK(sInfo.uiState == KERNAL_PROGRAM_RUNNABLE);
	MULTI_CHECK(strcmp(sInfo.szPath, MULTI_PATH) == 0);
	MULTI_CHECK(MultiNext(uiFirst, &sInfo));
	MULTI_CHECK(sInfo.uiProgram == uiSecond);
	MULTI_CHECK(!MultiNext(uiSecond, &sInfo));

	MULTI_CHECK(MultiEnd(uiFirst));
	MULTI_CHECK(MultiEnd(uiSecond));

	//Both are forgotten: neither is a child now.
	MULTI_CHECK(KernalWaitForProgram(uiFirst, 0, &uiExitCode) == KERNAL_RESULT_NOT_CHILD);
	MULTI_CHECK(KernalEndProgram(uiSecond) == KERNAL_RESULT_NOT_FOUND);
	MULTI_CHECK(!MultiNext(0xFF, &sInfo));
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// A child that sleeps, one that leaves a child behind, and the most that
// can run at once.
//
//////////////////////////////////////////////////////////////////////////
static int MultiChildren(void)
{
	SKernalProgramInfo	sInfo;
	uint8				auiPrograms[MULTI_PROGRAMS];
	uint8				uiProgram;
	uint8				uiOrphan;
	uint16				uiExitCode;
	uint16				uiStarted;
	uint16				i;

	MULTI_CHECK(KernalStartProgram(MULTI_PATH, MULTI_SLEEP, 0, &uiProgram) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, 2, &uiExitCode) == KERNAL_RESULT_RUNNING);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
	MULTI_CHECK(uiExitCode == MULTI_SLEPT);

	//The orphan's parent ended: it is the kernal's, and gone once it is ended.
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, MULTI_ORPHAN, 0, &uiProgram) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
	uiOrphan = (uint8)uiExitCode;
	MULTI_CHECK(uiOrphan != 0);
	MULTI_CHECK(MultiNext(0xFF, &sInfo));
	MULTI_CHECK((sInfo.uiProgram == uiOrphan) && (sInfo.uiParent == 0));
	MULTI_CHECK(KernalWaitForProgram(uiOrphan, 0, &uiExitCode) == KERNAL_RESULT_NOT_CHILD);
	MULTI_CHECK(KernalEndProgram(uiOrphan) == KERNAL_RESULT_SUCCESS);
	for (i = 0; (i < 100) && MultiNext(0xFF, &sInfo); i++)
	{
		KernalSleep(1);
	}
	MULTI_CHECK(!MultiNext(0xFF, &sInfo));

	//Thirteen with this one; the copier's ID is never given.
	uiStarted = 0;
	for (i = 0; i < MULTI_PROGRAMS; i++)
	{
		if (KernalStartProgram(MULTI_PATH, MULTI_SPIN, 0, &auiPrograms[i]) != KERNAL_RESULT_SUCCESS)
		{
			break;
		}
		MULTI_CHECK(auiPrograms[i] != 0xFB);
		uiStarted++;
	}
	MULTI_CHECK(uiStarted == MULTI_PROGRAMS - 1);
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, MULTI_SPIN, 0, &uiProgram) == KERNAL_RESULT_NO_PROCESS);
	for (i = 0; i < uiStarted; i++)
	{
		MULTI_CHECK(MultiEnd(auiPrograms[i]));
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The console: a background child's lines are dropped unless it was
// started to share it; giving the console away; sleeping.
//
//////////////////////////////////////////////////////////////////////////
static int MultiConsole(void)
{
	uint8	uiProgram;
	uint16	uiExitCode;

	MULTI_CHECK(KernalStartProgram(MULTI_PATH, MULTI_HIDDEN, 0, &uiProgram) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
	MULTI_CHECK(uiExitCode == MULTI_HIDDEN);
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, MULTI_SHARED, KERNAL_START_SHARE, &uiProgram) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
	MULTI_CHECK(uiExitCode == MULTI_SHARED);

	MULTI_CHECK(KernalGiveConsole(0xF2) == KERNAL_RESULT_NOT_FOUND);
	MULTI_CHECK(KernalSleep(3) == KERNAL_RESULT_SUCCESS);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	uint8	uiProgram;
	int		iFailed;

	switch (KernalGetArgument())
	{
	case MULTI_SPIN:
		for (;;)
		{
			guiMultiSpun++;
		}

	case MULTI_SLEEP:
		KernalSleep(MULTI_SLEEP_TICKS);
		return MULTI_SLEPT;

	case MULTI_ORPHAN:
		if (KernalStartProgram(MULTI_PATH, MULTI_SPIN, 0, &uiProgram) != KERNAL_RESULT_SUCCESS)
		{
			return 0;
		}
		return uiProgram;

	case MULTI_HIDDEN:
		printf("Hidden\n");
		return MULTI_HIDDEN;

	case MULTI_SHARED:
		printf("Shared\n");
		return MULTI_SHARED;
	}

	printf("Start\n");
	iFailed = MultiSpinners();
	if (iFailed == 0)
	{
		iFailed = MultiChildren();
	}
	if (iFailed == 0)
	{
		iFailed = MultiConsole();
	}

	//A spinner left running: the kernal ends it when this exits.
	KernalStartProgram(MULTI_PATH, MULTI_SPIN, 0, &uiProgram);
	printf("End\n");
	return iFailed;
}

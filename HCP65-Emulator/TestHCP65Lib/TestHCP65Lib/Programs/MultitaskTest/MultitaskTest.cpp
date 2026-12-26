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
//  6  Maps the shared block its argument's high byte names at MULTI_CHILD_BANK, checks what its parent wrote there,
//     answers, and exits with 6 (or the line of the check that failed, 0x100 and up).
//  7  Maps the shared block, says so in it, sleeps MULTI_SLEEP_TICKS and exits with 7.
//  8  Shares a block of its own and exits with its ID without unmapping it: the kernal frees it.
//  9  Maps the shared block and counts in its first word forever, without a kernal call.
// 10  Writes to a bank it hasn't, then spins without a kernal call: the interrupt ends it.
// 11  Reads from a bank it hasn't, which nothing notices, makes a kernal call and exits with 11.
// 12  Writes to one with interrupts off, then makes a kernal call, which ends it.  It exits with 12 if nothing does.
// 13  Writes to one with interrupts off, then spins: the end of its turn ends it.
//The start up program with 14 checks only that 12 exits, on a machine without the Bad Access board.
//The shared memory checks (MultiShared) map blocks at different banks in parent and child: offsets, not pointers.
//The key check (MultiKey) waits for a key typed on the console (the UART: the test types it once "Key" is shown)
//while a child counts; the count goes on while it sleeps.
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "HCP65User.h"


#define MULTI_PATH			"\\multi.exe"
#define MULTI_SPIN			1
#define MULTI_SLEEP			2
#define MULTI_ORPHAN		3
#define MULTI_HIDDEN		4
#define MULTI_SHARED		5
#define MULTI_MAP			6
#define MULTI_HOLD			7
#define MULTI_OWN			8
#define MULTI_COUNT			9
#define MULTI_WILD_WRITE	10
#define MULTI_WILD_READ		11
#define MULTI_WILD_CALL		12
#define MULTI_WILD_HELD		13
#define MULTI_NO_BOARD		14
#define MULTI_SLEEP_TICKS	20
#define MULTI_PARENT_BANK	0xF80000	//Where the parent maps its shared blocks (two banks, below the maths tables),
#define MULTI_CHILD_BANK	0xE00000	//and its children.
#define MULTI_LIMIT_BANK	0xE80000	//The parent's blocks of one bank each, to the most there can be.
#define MULTI_WILD_ADDRESS	0xD01234	//In a bank of the heap's no program here is given.
#define MULTI_WILD_TICKS	(2 * KERNAL_TICKS_PER_SECOND)
#define MULTI_KEY_TICKS		(10 * KERNAL_DEVICE_TICKS_PER_SECOND)
#define MULTI_SLEPT			42
#define MULTI_PROGRAMS		13		//Programs that can run at once.

#define MULTI_CHECK(bTrue)	if (!(bTrue)) { return __LINE__; }
#define MULTI_ARGUMENT(uiMode, uiShared)	((uint16)((uiMode) | ((uint16)(uiShared) << 8)))


static volatile uint16	guiMultiSpun;
static volatile uint8	guiMultiRead;
static const uint8		gauiMultiHold[] = { 0x78, 0x6B };	//sei  rtl: interrupts off, as Libc65's atomics have them.


static char		gszArguments[KERNAL_NUMBER_ARGUMENTS];	//A number as the arguments of a program it runs (KernalNumberArguments).


//////////////////////////////////////////////////////////////////////////
//
// The program after uiAfter (KernalNextProgram), into *psInfo: false
// after the last.
//
//////////////////////////////////////////////////////////////////////////
static bool MultiNext(uint16 uiAfter, SKernalProgramInfo* psInfo)
{
	memset(psInfo, 0, sizeof(SKernalProgramInfo));
	return KernalNextProgram(uiAfter, psInfo) == KERNAL_RESULT_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Ends uiProgram, a child, and waits for it: true if it was ended.
//
//////////////////////////////////////////////////////////////////////////
static bool MultiEnd(uint16 uiProgram)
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
	uint16				uiFirst;
	uint16				uiSecond;
	uint16				uiExitCode;

	MULTI_CHECK(KernalProgramID() == 0xFF);
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_SPIN, gszArguments), 0, &uiFirst) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_SPIN, gszArguments), 0, &uiSecond) == KERNAL_RESULT_SUCCESS);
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
	uint16				auiPrograms[MULTI_PROGRAMS];
	uint16				uiProgram;
	uint16				uiOrphan;
	uint16				uiExitCode;
	uint16				uiStarted;
	uint16				i;

	MULTI_CHECK(KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_SLEEP, gszArguments), 0, &uiProgram) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, 2, &uiExitCode) == KERNAL_RESULT_RUNNING);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
	MULTI_CHECK(uiExitCode == MULTI_SLEPT);

	//The orphan's parent ended: it is the kernal's, and gone once it is ended.
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_ORPHAN, gszArguments), 0, &uiProgram) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
	uiOrphan = uiExitCode;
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
		if (KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_SPIN, gszArguments), 0, &auiPrograms[i]) != KERNAL_RESULT_SUCCESS)
		{
			break;
		}
		MULTI_CHECK(auiPrograms[i] != 0xFB);
		uiStarted++;
	}
	MULTI_CHECK(uiStarted == MULTI_PROGRAMS - 1);
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_SPIN, gszArguments), 0, &uiProgram) == KERNAL_RESULT_NO_PROCESS);
	for (i = 0; i < uiStarted; i++)
	{
		MULTI_CHECK(MultiEnd(auiPrograms[i]));
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The console: a background child's lines are dropped unless it was
// started to share it; giving the console away; sleeping, the timer's
// ticks (as long as the sleep at least) and Libc65's clock, which is
// them in milliseconds.
//
//////////////////////////////////////////////////////////////////////////
static int MultiConsole(void)
{
	uint16	uiProgram;
	uint16	uiExitCode;
	uint32	uiTicks;
	uint32	uiAfter;
	clock_t	tClock;

	MULTI_CHECK(KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_HIDDEN, gszArguments), 0, &uiProgram) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
	MULTI_CHECK(uiExitCode == MULTI_HIDDEN);
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_SHARED, gszArguments), KERNAL_START_SHARE, &uiProgram) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
	MULTI_CHECK(uiExitCode == MULTI_SHARED);

	MULTI_CHECK(KernalGiveConsole(0xF2) == KERNAL_RESULT_NOT_FOUND);
	uiTicks = KernalGetTicks();
	MULTI_CHECK(uiTicks != 0);
	MULTI_CHECK(KernalSleep(8) == KERNAL_RESULT_SUCCESS);
	uiAfter = KernalGetTicks();
	MULTI_CHECK((uiAfter - uiTicks >= 8) && (uiAfter - uiTicks < 100));
	tClock = clock();
	MULTI_CHECK(tClock >= (clock_t)(((uint64)uiAfter * CLOCKS_PER_SEC) / KERNAL_TICKS_PER_SECOND));
	MULTI_CHECK(tClock < (clock_t)(((uint64)(uiAfter + 100) * CLOCKS_PER_SEC) / KERNAL_TICKS_PER_SECOND));
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The banks of main memory no program has (KernalMemoryInfo).
//
//////////////////////////////////////////////////////////////////////////
static uint16 MultiFreeBanks(void)
{
	SKernalMemoryInfo	sInfo;

	memset(&sInfo, 0, sizeof(SKernalMemoryInfo));
	KernalMemoryInfo(&sInfo);
	return sInfo.uiFreeBanks;
}


//////////////////////////////////////////////////////////////////////////
//
// Starts a child doing uiMode with the shared block uiShared and waits
// for it: its exit code, or 0 if it couldn't run.
//
//////////////////////////////////////////////////////////////////////////
static uint16 MultiRunChild(uint16 uiMode, uint8 uiShared)
{
	uint16	uiProgram;
	uint16	uiExitCode;

	if (KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_ARGUMENT(uiMode, uiShared), gszArguments), 0, &uiProgram) != KERNAL_RESULT_SUCCESS)
	{
		return 0;
	}
	uiExitCode = 0;
	if (KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) != KERNAL_RESULT_EXITED)
	{
		return 0;
	}
	return uiExitCode;
}


//////////////////////////////////////////////////////////////////////////
//
// Shared memory (MultiprocessingPlan.txt A8): a block of two banks, seen
// by a child at other banks; freed by the last unmap, or a program's end;
// the most blocks there can be; and the calls' refusals.
//
//////////////////////////////////////////////////////////////////////////
static int MultiShared(void)
{
	volatile uint8*	puiBlock;
	uint8			auiShared[KERNAL_MAX_SHARED_BLOCKS];
	uint8			uiShared;
	uint8			uiOther;
	uint16			uiProgram;
	uint16			uiFree;
	uint16			uiHeld;
	uint16			uiExitCode;
	uint16			i;

	uiFree = MultiFreeBanks();
	MULTI_CHECK(KernalShareBanks((void*)(MULTI_PARENT_BANK + 0x100), 1, &uiShared) == KERNAL_RESULT_BAD_ADDRESS);
	MULTI_CHECK(KernalShareBanks((void*)KERNAL_HEAP_END, 1, &uiShared) == KERNAL_RESULT_BAD_ADDRESS);
	MULTI_CHECK(KernalShareBanks((void*)MULTI_PARENT_BANK, 0, &uiShared) == KERNAL_RESULT_BAD_ADDRESS);
	MULTI_CHECK(KernalShareBanks((void*)0x000000, 1, &uiShared) == KERNAL_RESULT_BAD_ADDRESS);
	MULTI_CHECK(MultiFreeBanks() == uiFree);

	//Two banks, cleared, the second after the first in the block whichever physical banks they are.
	uiShared = 0;
	MULTI_CHECK(KernalShareBanks((void*)MULTI_PARENT_BANK, 2, &uiShared) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK((uiShared >= 1) && (uiShared <= KERNAL_MAX_SHARED_BLOCKS));
	MULTI_CHECK(MultiFreeBanks() == uiFree - 2);
	puiBlock = (volatile uint8*)MULTI_PARENT_BANK;
	MULTI_CHECK((puiBlock[0] == 0) && (puiBlock[0xFFFF] == 0) && (puiBlock[0x10000] == 0) && (puiBlock[0x1FFFF] == 0));
	puiBlock[0] = 0x5A;
	puiBlock[0x10000] = 0xA5;

	//What the block's banks can't be used for.
	MULTI_CHECK(KernalMapBanks((void*)(MULTI_PARENT_BANK + 0x10000), 1) == KERNAL_RESULT_BAD_ADDRESS);
	MULTI_CHECK(KernalMapShared(uiShared, (void*)MULTI_CHILD_BANK) == KERNAL_RESULT_BAD_ADDRESS);
	MULTI_CHECK(KernalMapShared(0, (void*)MULTI_CHILD_BANK) == KERNAL_RESULT_NOT_FOUND);
	MULTI_CHECK(KernalMapShared(KERNAL_MAX_SHARED_BLOCKS + 1, (void*)MULTI_CHILD_BANK) == KERNAL_RESULT_NOT_FOUND);
	MULTI_CHECK(KernalUnmapShared((void*)(MULTI_PARENT_BANK + 0x10000)) == KERNAL_RESULT_BAD_ADDRESS);
	MULTI_CHECK(KernalUnmapShared((void*)MULTI_CHILD_BANK) == KERNAL_RESULT_BAD_ADDRESS);

	//A child sees it at its own bank, and answers in it; its end leaves the block mapped here.
	MULTI_CHECK(MultiRunChild(MULTI_MAP, uiShared) == MULTI_MAP);
	MULTI_CHECK(puiBlock[1] == 0x77);
	MULTI_CHECK(puiBlock[0x10001] == 0x88);
	MULTI_CHECK(MultiFreeBanks() == uiFree - 2);

	//Unmapped here while a child still maps it: freed only when the child ends.
	puiBlock[2] = 0;
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_ARGUMENT(MULTI_HOLD, uiShared), gszArguments), 0, &uiProgram) == KERNAL_RESULT_SUCCESS);
	for (i = 0; (i < 100) && (puiBlock[2] == 0); i++)
	{
		KernalSleep(1);
	}
	MULTI_CHECK(puiBlock[2] == 1);
	uiHeld = MultiFreeBanks();		//The child's own banks are out too.
	MULTI_CHECK(KernalUnmapShared((void*)MULTI_PARENT_BANK) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(MultiFreeBanks() == uiHeld);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, 0, &uiExitCode) == KERNAL_RESULT_RUNNING);
	MULTI_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
	MULTI_CHECK(uiExitCode == MULTI_HOLD);
	MULTI_CHECK(MultiFreeBanks() == uiFree);
	MULTI_CHECK(KernalMapShared(uiShared, (void*)MULTI_PARENT_BANK) == KERNAL_RESULT_NOT_FOUND);

	//The banks are heap banks again.
	MULTI_CHECK(KernalMapBanks((void*)MULTI_PARENT_BANK, 1) == KERNAL_RESULT_SUCCESS);
	MULTI_CHECK(KernalUnmapBanks((void*)MULTI_PARENT_BANK, 1) == KERNAL_RESULT_SUCCESS);

	//A block left mapped by a program that ends is freed with it.
	uiOther = (uint8)MultiRunChild(MULTI_OWN, 0);
	MULTI_CHECK((uiOther >= 1) && (uiOther <= KERNAL_MAX_SHARED_BLOCKS));
	MULTI_CHECK(KernalMapShared(uiOther, (void*)MULTI_PARENT_BANK) == KERNAL_RESULT_NOT_FOUND);
	MULTI_CHECK(MultiFreeBanks() == uiFree);

	//The most there can be at once.
	for (i = 0; i < KERNAL_MAX_SHARED_BLOCKS; i++)
	{
		MULTI_CHECK(KernalShareBanks((void*)(MULTI_LIMIT_BANK + ((uint32)i << 16)), 1, &auiShared[i]) == KERNAL_RESULT_SUCCESS);
	}
	MULTI_CHECK(KernalShareBanks((void*)MULTI_PARENT_BANK, 1, &uiShared) == KERNAL_RESULT_NO_MEMORY);
	MULTI_CHECK(MultiFreeBanks() == uiFree - KERNAL_MAX_SHARED_BLOCKS);
	for (i = 0; i < KERNAL_MAX_SHARED_BLOCKS; i++)
	{
		MULTI_CHECK(KernalUnmapShared((void*)(MULTI_LIMIT_BANK + ((uint32)i << 16))) == KERNAL_RESULT_SUCCESS);
	}
	MULTI_CHECK(MultiFreeBanks() == uiFree);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Waits for a key, which the test types once "Key" is on the console,
// while a child counts in a shared block: the count goes on while this
// sleeps, and the key wakes it.
//
//////////////////////////////////////////////////////////////////////////
static int MultiKey(void)
{
	volatile uint16*	puiCount;
	uint8				uiShared;
	uint16				uiProgram;
	uint16				uiCount;
	uint32				uiDone;
	char				c;
	uint16				i;

	MULTI_CHECK(KernalShareBanks((void*)MULTI_PARENT_BANK, 1, &uiShared) == KERNAL_RESULT_SUCCESS);
	puiCount = (volatile uint16*)MULTI_PARENT_BANK;
	MULTI_CHECK(KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_ARGUMENT(MULTI_COUNT, uiShared), gszArguments), 0, &uiProgram) == KERNAL_RESULT_SUCCESS);
	for (i = 0; (i < 100) && (*puiCount == 0); i++)
	{
		KernalSleep(1);
	}
	MULTI_CHECK(*puiCount != 0);

	uiDone = 0;
	MULTI_CHECK(KernalDeviceRead(KERNAL_STANDARD_INPUT, 0, &c, 1, &uiDone) == KERNAL_DEVICE_SUCCESS);
	MULTI_CHECK(uiDone == 0);
	printf("Key\n");
	uiCount = *puiCount;
	MULTI_CHECK(KernalDeviceWait(KERNAL_STANDARD_INPUT, KERNAL_CONSOLE_WAIT_INPUT, MULTI_KEY_TICKS) == KERNAL_DEVICE_SUCCESS);
	MULTI_CHECK(*puiCount != uiCount);
	MULTI_CHECK(KernalDeviceRead(KERNAL_STANDARD_INPUT, 0, &c, 1, &uiDone) == KERNAL_DEVICE_SUCCESS);
	MULTI_CHECK((uiDone == 1) && (c == 'k'));

	MULTI_CHECK(MultiEnd(uiProgram));
	MULTI_CHECK(KernalUnmapShared((void*)MULTI_PARENT_BANK) == KERNAL_RESULT_SUCCESS);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// A child that writes to a bank it hasn't (modes 10, 12 and 13), or reads
// one (11).
//
//////////////////////////////////////////////////////////////////////////
static int MultiWildChild(uint16 uiMode)
{
	volatile uint8*	puiWild;

	puiWild = (volatile uint8*)MULTI_WILD_ADDRESS;
	if ((uiMode == MULTI_WILD_CALL) || (uiMode == MULTI_WILD_HELD))
	{
		((void (*)(void))gauiMultiHold)();
	}
	if (uiMode == MULTI_WILD_READ)
	{
		guiMultiRead = *puiWild;
	}
	else
	{
		*puiWild = 0x42;
	}
	if ((uiMode == MULTI_WILD_CALL) || (uiMode == MULTI_WILD_READ))
	{
		KernalProgramID();
		return uiMode;
	}
	for (;;)
	{
		guiMultiSpun++;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Children that write to a bank they haven't are ended, however they go on
// (MultiWildChild), and the spinner that runs beside them isn't: the bad
// access is put down to the program that made it.  One that only reads such
// a bank exits.
//
//////////////////////////////////////////////////////////////////////////
static int MultiWild(void)
{
	uint16	uiSpinner;
	uint16	uiProgram;
	uint16	uiExitCode;
	uint16	uiMode;

	MULTI_CHECK(KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_SPIN, gszArguments), 0, &uiSpinner) == KERNAL_RESULT_SUCCESS);
	for (uiMode = MULTI_WILD_WRITE; uiMode <= MULTI_WILD_HELD; uiMode++)
	{
		MULTI_CHECK(KernalStartProgram(MULTI_PATH, KernalNumberArguments(uiMode, gszArguments), 0, &uiProgram) == KERNAL_RESULT_SUCCESS);
		uiExitCode = 1;
		MULTI_CHECK(KernalWaitForProgram(uiProgram, MULTI_WILD_TICKS, &uiExitCode) == ((uiMode == MULTI_WILD_READ) ? KERNAL_RESULT_EXITED : KERNAL_RESULT_BAD_ACCESS));
		MULTI_CHECK(uiExitCode == ((uiMode == MULTI_WILD_READ) ? MULTI_WILD_READ : 0));
		MULTI_CHECK(KernalWaitForProgram(uiSpinner, 0, &uiExitCode) == KERNAL_RESULT_RUNNING);
	}
	MULTI_CHECK(MultiEnd(uiSpinner));
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Without the Bad Access board nothing notices: the child exits.
//
//////////////////////////////////////////////////////////////////////////
static int MultiNoBoard(void)
{
	uint16	uiExitCode;

	uiExitCode = 0;
	MULTI_CHECK(KernalExecute(MULTI_PATH, KernalNumberArguments(MULTI_WILD_CALL, gszArguments), &uiExitCode) == KERNAL_RESULT_EXITED);
	MULTI_CHECK(uiExitCode == MULTI_WILD_CALL);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// A child's part with the shared block uiShared (modes 6 to 9).
//
//////////////////////////////////////////////////////////////////////////
static int MultiChildShared(uint16 uiMode, uint8 uiShared)
{
	volatile uint8*	puiBlock;
	uint8			uiOwn;

	puiBlock = (volatile uint8*)MULTI_CHILD_BANK;
	if (uiMode == MULTI_OWN)
	{
		MULTI_CHECK(KernalShareBanks((void*)MULTI_CHILD_BANK, 1, &uiOwn) == KERNAL_RESULT_SUCCESS);
		return uiOwn;
	}
	MULTI_CHECK(KernalMapShared(uiShared, (void*)MULTI_CHILD_BANK) == KERNAL_RESULT_SUCCESS);
	switch (uiMode)
	{
	case MULTI_MAP:
		MULTI_CHECK((puiBlock[0] == 0x5A) && (puiBlock[0x10000] == 0xA5));
		MULTI_CHECK(KernalMapShared(uiShared, (void*)MULTI_LIMIT_BANK) == KERNAL_RESULT_BAD_ADDRESS);
		puiBlock[1] = 0x77;
		puiBlock[0x10001] = 0x88;
		return MULTI_MAP;

	case MULTI_HOLD:
		puiBlock[2] = 1;
		KernalSleep(MULTI_SLEEP_TICKS);
		return MULTI_HOLD;

	case MULTI_COUNT:
		for (;;)
		{
			(*(volatile uint16*)puiBlock)++;
		}
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(int argc, char** argv)
{
	uint16	uiProgram;
	uint16	uiArgument;
	int		iFailed;

	uiArgument = KernalArgumentNumber(argc, argv);
	if (uiArgument == MULTI_NO_BOARD)
	{
		return MultiNoBoard();
	}
	if ((uiArgument >= MULTI_WILD_WRITE) && (uiArgument <= MULTI_WILD_HELD))
	{
		return MultiWildChild(uiArgument);
	}
	if ((uiArgument & 0xFF) >= MULTI_MAP)
	{
		iFailed = MultiChildShared((uint16)(uiArgument & 0xFF), (uint8)(uiArgument >> 8));
		return ((iFailed > MULTI_COUNT) && (iFailed < 0x100)) ? iFailed + 0x100 : iFailed;
	}
	switch (uiArgument)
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
		if (KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_SPIN, gszArguments), 0, &uiProgram) != KERNAL_RESULT_SUCCESS)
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
	if (iFailed == 0)
	{
		iFailed = MultiWild();
	}
	if (iFailed == 0)
	{
		iFailed = MultiShared();
	}
	if (iFailed == 0)
	{
		iFailed = MultiKey();
	}

	//A spinner left running: the kernal ends it when this exits.
	KernalStartProgram(MULTI_PATH, KernalNumberArguments(MULTI_SPIN, gszArguments), 0, &uiProgram);
	printf("End\n");
	return iFailed;
}

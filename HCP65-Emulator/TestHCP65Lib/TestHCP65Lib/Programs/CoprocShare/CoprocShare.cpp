//share.exe, TestHCP65KernalCoprocessorShare's program (TestHCP65KernalCoprocessor.cpp): several programs sharing the
//Coprocessor Boards (Kernal/BlitterSharingPlan.txt part B).  Run as the start up program it starts copies of itself on
//the processors a check names, which do as the low byte of their argument says (SHARE_*, their shared block in the high
//byte), and prints a line for each check.  It exits with the checks that failed, SHARE_FAILED_*, 0 if none did.
//Argument 0: the Small Mainboard's checks, both programs on MPU0.
//Argument 1: Mainboard Full's, the programs on MPU1, or one there and one on MPU0.
//Argument 2: Mainboard Full's with two Coprocessor Boards.
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "HCP65User.h"
#include "HCP65CoprocessorBoard.h"
#include "HCP65UARTBoard.h"
#include "HCP65VideoBoard.h"
#include "HCP65VIABoard.h"
#include "../CoprocTest/CoprocTest.h"


#define SHARE_PATH				"\\share.exe"
#define SHARE_PROGRAM			"\\coproc.cop"
#define SHARE_PARENT_BANK		0xF80000		//Where the parent maps the shared block, below the maths tables,
#define SHARE_CHILD_BANK		0xE00000		//and its children do.

//What a copy does.
#define SHARE_SMALL				0
#define SHARE_FULL				1
#define SHARE_TWO_BOARDS		2
#define SHARE_HOLD				3		//Opens coprocessor 0, loads it, waits to be told to go on and runs a job.
#define SHARE_TRY				4		//Exits with what opening coprocessor 0 gives.
#define SHARE_WAIT				5		//Opens coprocessor 0 and waits SHARE_WAIT_TICKS for a touch that doesn't come.
#define SHARE_USE				6		//Opens coprocessor 1, loads it and runs a job, all while the other still waits.
#define SHARE_FILE				7		//Asks a file's size while the other still waits.
#define SHARE_UART_WAIT			8		//Opens MPU1's TTL port and waits SHARE_UART_TICKS for what doesn't come.
#define SHARE_UART_OPEN			9		//Opens MPU1's RS232 port, sleeping while the other waits, and uses its handle.
#define SHARE_VIA_OPEN			10		//Opens MPU1's VIA Board meanwhile, and uses its handle once the RS232 port is open.
#define SHARE_VBLANK			11		//Waits on MPU0's Video Board, whose wait is for what comes after it begins.
#define SHARE_ASK				12		//Allocates what one board has, and more (ShareAsk).
#define SHARE_THREE				13		//Allocates three as the other copy does, and keeps them until told to go on.
#define SHARE_FOUR				14		//Four.
#define SHARE_TIME				15		//Times SHARE_TIME_JOBS jobs, its exit code their ticks (KERNAL_TICKS_PER_SECOND).
#define SHARE_CALLS				16		//Many short calls to MPU0, which mustn't wait for ticks (ShareCalls).
#define SHARE_MAP				17		//Maps coprocessors' memory in every way (ShareMap), and keeps 0's mapped until ended.
#define SHARE_SECOND			0x80	//With SHARE_THREE or SHARE_FOUR: the second copy.

#define SHARE_FAILED_OWNER		0x01	//Two programs had one coprocessor.
#define SHARE_FAILED_USE		0x02	//A wait held up another program's use of the board's other coprocessors.
#define SHARE_FAILED_FILE		0x04	//A wait held up another program's calls to MPU0.
#define SHARE_FAILED_ENDED		0x08	//A program ended in a wait kept its coprocessor.
#define SHARE_FAILED_HANDLE		0x10	//One handle was given to two programs.
#define SHARE_FAILED_VBLANK		0x20	//A wait on MPU0's Video Board for its next vertical blank wasn't over.
#define SHARE_FAILED_ASK		0x40	//Allocating gave the wrong coprocessors, or the wrong answer.
#define SHARE_FAILED_ALLOCATE	0x80	//Two programs allocating at once weren't given what each should have.
#define SHARE_FAILED_CALLS		0x100	//A forwarded call waited for a tick.
#define SHARE_FAILED_MAP		0x200	//A coprocessor's memory mapped into a program wasn't as it should be.
#define SHARE_FAILED_SET_UP		0x8000	//The checks couldn't be run.

#define SHARE_WAIT_TICKS		1024	//Four seconds: far longer than what the other does meanwhile.
#define SHARE_UART_TICKS		256
#define SHARE_JOB_TICKS			(KERNAL_DEVICE_TICKS_PER_SECOND * 4)
#define SHARE_CHILD_TICKS		(KERNAL_DEVICE_TICKS_PER_SECOND * 12)	//The most a child takes.
#define SHARE_HEAP_BANKS		8		//Of a mapping's 16, asked of the heap.
#define SHARE_SETTLE_TICKS		16		//For a child that said it is about to sleep to be asleep.

#define SHARE_TIME_JOBS			64
#define SHARE_NUM_CALLS			256
#define SHARE_CALLS_TICKS		208		//Fewer than this for them: between what they take and a tick each.
#define SHARE_TIME_FAILED		0x8000
#define SHARE_MAX_UNITS			8		//Two boards' coprocessors.
#define SHARE_BOARD_UNITS		4
#define SHARE_MAX_OPENS			40		//More than the handles MPU0 has.
#define SHARE_NOWHERE			((uint16*)0xE00000)	//Where the parent, and SHARE_ASK's copy, have no memory.

#define SHARE_CHECK(bTrue)		if (!(bTrue)) { return __LINE__; }


//The block the parent and its children share: each word is written by one of them.
struct SShareBlock
{
	volatile uint16	uiReady;		//SHARE_HOLD: coprocessor 0 is its, and loaded.
	volatile uint16	uiGo;			//The parent: go on.
	volatile uint16	uiWaiting;		//SHARE_WAIT and SHARE_UART_WAIT: 1 as the wait starts, 2 when it is over.
	volatile uint16	uiOpened;		//SHARE_UART_OPEN: its handle.
	volatile uint16	uiOther;		//SHARE_VIA_OPEN: its handle.
	volatile uint16	auiHere[2];		//SHARE_THREE and SHARE_FOUR, each copy's: 1 when it is ready to allocate,
	volatile uint16	auiGot[2];		//and 1 more than what allocating gave.
};


static CCoprocessor		gacShare[SHARE_MAX_UNITS];
static SCoprocTestJob	gsShareJob;
static SShareBlock*		gpsShare;
static uint8			guiShareBlock;
static char				gszArguments[KERNAL_NUMBER_ARGUMENTS];


//////////////////////////////////////////////////////////////////////////
//
// Up to uiTicks for *puiWord to be uiValue or more: whether it was.
//
//////////////////////////////////////////////////////////////////////////
static bool ShareWaitFor(volatile uint16* puiWord, uint16 uiValue, uint16 uiTicks)
{
	uint16	i;

	for (i = 0; (i < uiTicks) && (*puiWord < uiValue); i++)
	{
		KernalSleep(1);
	}
	return *puiWord >= uiValue;
}


//////////////////////////////////////////////////////////////////////////
//
// pcUnit, the program's (stopped, coproc.cop loaded), given
// A and the identity to multiply, and what comes back checked: A.
// 0 or the line of the check that failed.
//
//////////////////////////////////////////////////////////////////////////
static int ShareJob(CCoprocessor* pcUnit, int32 iSeed)
{
	int		i;

	memset(&gsShareJob, 0, sizeof(gsShareJob));
	for (i = 0; i < COPROC_TEST_SIZE * COPROC_TEST_SIZE; i++)
	{
		gsShareJob.aiA[i] = iSeed * (i + 1) - 7;
	}
	for (i = 0; i < COPROC_TEST_SIZE; i++)
	{
		gsShareJob.aiB[i * COPROC_TEST_SIZE + i] = 1;
	}
	gsShareJob.uiRows = COPROC_TEST_SIZE;
	SHARE_CHECK(pcUnit->WriteJob(offsetof(SCoprocTestJob, aiA), gsShareJob.aiA, sizeof(gsShareJob.aiA) * 2) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(pcUnit->WriteJob(offsetof(SCoprocTestJob, uiFirstRow), &gsShareJob.uiFirstRow, sizeof(uint16) * 2) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(pcUnit->Start(COPROC_TEST_MULTIPLY) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(pcUnit->Finish(SHARE_JOB_TICKS) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(pcUnit->ReadJob(0, &gsShareJob, sizeof(gsShareJob)) == KERNAL_DEVICE_SUCCESS);
	for (i = 0; i < COPROC_TEST_SIZE * COPROC_TEST_SIZE; i++)
	{
		SHARE_CHECK(gsShareJob.aiC[i] == iSeed * (i + 1) - 7);
	}
	return 0;
}


static uint16 ShareLoad(CCoprocessor* pcUnit)
{
	return pcUnit->Load(SHARE_PROGRAM, COPROC_TEST_ID, COPROC_TEST_VERSION, sizeof(SCoprocTestJob), SHARE_JOB_TICKS);
}


//////////////////////////////////////////////////////////////////////////
//
// SHARE_HOLD: coprocessor 0 is this program's until it has run a job.
//
//////////////////////////////////////////////////////////////////////////
static int ShareHold(void)
{
	SHARE_CHECK(gacShare[0].Open(0, 0) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(ShareLoad(&gacShare[0]) == KERNAL_DEVICE_SUCCESS);
	gpsShare->uiReady = 1;
	SHARE_CHECK(ShareWaitFor(&gpsShare->uiGo, 1, SHARE_CHILD_TICKS));
	return ShareJob(&gacShare[0], 5);
}


//////////////////////////////////////////////////////////////////////////
//
// SHARE_WAIT: its coprocessor is held in reset, so the wait lasts until
// its time is up or the program is ended.
//
//////////////////////////////////////////////////////////////////////////
static int ShareWait(void)
{
	SHARE_CHECK(gacShare[0].Open(0, 0) == KERNAL_DEVICE_SUCCESS);
	gpsShare->uiWaiting = 1;
	SHARE_CHECK(gacShare[0].Wait(SHARE_WAIT_TICKS) == KERNAL_DEVICE_TIMEOUT);
	gpsShare->uiWaiting = 2;
	return 0;
}


static int ShareUse(void)
{
	int		iResult;

	SHARE_CHECK(gacShare[0].Open(0, 1) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(ShareLoad(&gacShare[0]) == KERNAL_DEVICE_SUCCESS);
	iResult = ShareJob(&gacShare[0], 9);
	if (iResult != 0)
	{
		return iResult;
	}
	SHARE_CHECK(gpsShare->uiWaiting == 1);
	return 0;
}


static int ShareFile(void)
{
	SHARE_CHECK(KernalFileSize(SHARE_PROGRAM) != 0xFFFFFFFF);
	SHARE_CHECK(gpsShare->uiWaiting == 1);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// pcUnit's memory, mapped at uiAddress, holds its job block: written
// there and read by the driver, then the other way.
//
//////////////////////////////////////////////////////////////////////////
static int ShareMapped(CCoprocessor* pcUnit, uint32 uiAddress, uint16 uiRows)
{
	SCoprocTestJob*	psJob;
	uint16			uiRead;

	psJob = (SCoprocTestJob*)(uiAddress + pcUnit->GetJob());
	SHARE_CHECK(psJob->sHeader.uiID == COPROC_TEST_ID);
	psJob->uiRows = uiRows;
	SHARE_CHECK(pcUnit->ReadJob(offsetof(SCoprocTestJob, uiRows), &uiRead, sizeof(uint16)) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(uiRead == uiRows);
	uiRows++;
	SHARE_CHECK(pcUnit->WriteJob(offsetof(SCoprocTestJob, uiRows), &uiRows, sizeof(uint16)) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(psJob->uiRows == uiRows);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// SHARE_MAP (B3): coprocessors' memory mapped into the program, the same
// on every processor.  It is refused while the coprocessor runs, and Run
// while it is mapped; mapped again it is where it was, the other goes
// elsewhere, and the heap can't have its banks.  Unmapped, it runs.  One
// handle of two closed leaves it mapped and the last takes it out, so the
// heap can have the banks.  The program is then ended by the parent with
// coprocessor 0 mapped.
//
//////////////////////////////////////////////////////////////////////////
static int ShareMap(void)
{
	uint32	uiAddress;
	uint32	uiAgain;
	uint32	uiOther;
	int		iResult;

	SHARE_CHECK((gacShare[0].Open(0, 0) == KERNAL_DEVICE_SUCCESS) && (gacShare[1].Open(0, 1) == KERNAL_DEVICE_SUCCESS));
	SHARE_CHECK((ShareLoad(&gacShare[0]) == KERNAL_DEVICE_SUCCESS) && (ShareLoad(&gacShare[1]) == KERNAL_DEVICE_SUCCESS));
	SHARE_CHECK(gacShare[0].Map(&uiAddress) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK((uiAddress != 0) && ((uiAddress & 0xFFFF) == 0));
	SHARE_CHECK((gacShare[0].Map(&uiAgain) == KERNAL_DEVICE_SUCCESS) && (uiAgain == uiAddress));
	SHARE_CHECK((gacShare[1].Map(&uiOther) == KERNAL_DEVICE_SUCCESS) && (uiOther != uiAddress));
	iResult = ShareMapped(&gacShare[0], uiAddress, 5);
	SHARE_CHECK(iResult == 0);
	iResult = ShareMapped(&gacShare[1], uiOther, 9);
	SHARE_CHECK(iResult == 0);
	SHARE_CHECK(KernalMapBanks((void*)uiAddress, SHARE_HEAP_BANKS) != KERNAL_RESULT_SUCCESS);
	SHARE_CHECK(gacShare[0].Run() == KERNAL_DEVICE_IN_USE);
	SHARE_CHECK((gacShare[0].Unmap() == KERNAL_DEVICE_SUCCESS) && (gacShare[1].Unmap() == KERNAL_DEVICE_SUCCESS));
	iResult = ShareJob(&gacShare[0], 3);
	if (iResult != 0)
	{
		return iResult;
	}

	SHARE_CHECK(gacShare[2].Open(0, 0) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(gacShare[0].Run() == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(gacShare[0].Map(&uiAgain) == KERNAL_DEVICE_IN_USE);
	SHARE_CHECK(gacShare[0].Stop() == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(gacShare[0].Map(&uiAddress) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(gacShare[2].Close() == KERNAL_DEVICE_SUCCESS);
	iResult = ShareMapped(&gacShare[0], uiAddress, 6);
	SHARE_CHECK(iResult == 0);
	SHARE_CHECK(gacShare[0].Close() == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(KernalMapBanks((void*)uiAddress, SHARE_HEAP_BANKS) == KERNAL_RESULT_SUCCESS);
	SHARE_CHECK(KernalUnmapBanks((void*)uiAddress, SHARE_HEAP_BANKS) == KERNAL_RESULT_SUCCESS);

	SHARE_CHECK(gacShare[0].Open(0, 0) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(gacShare[0].Map(&uiAddress) == KERNAL_DEVICE_SUCCESS);
	gpsShare->uiReady = 1;
	ShareWaitFor(&gpsShare->uiGo, 1, SHARE_CHILD_TICKS);
	return __LINE__;
}


//////////////////////////////////////////////////////////////////////////
//
// The three programs of the handle check, all on MPU1: while one waits on
// the UART Board's TTL port, which keeps the board's calls waiting, one
// opens its RS232 port and one the VIA Board.  Each then uses its handle.
//
//////////////////////////////////////////////////////////////////////////
static int ShareUARTWait(void)
{
	uint16	uiHandle;

	SHARE_CHECK(KernalDeviceOpen(UART_BOARD_MANUFACTURER, UART_BOARD_NAME, KERNAL_DEVICE_ON(1), UART_BOARD_TTL, &uiHandle) == KERNAL_DEVICE_SUCCESS);
	gpsShare->uiWaiting = 1;
	SHARE_CHECK(KernalDeviceWait(uiHandle, UART_WAIT_RX | 1, SHARE_UART_TICKS) == KERNAL_DEVICE_TIMEOUT);
	gpsShare->uiWaiting = 2;
	return 0;
}


static int ShareUARTOpen(void)
{
	uint32	uiLines;
	uint16	uiHandle;

	SHARE_CHECK(KernalDeviceOpen(UART_BOARD_MANUFACTURER, UART_BOARD_NAME, KERNAL_DEVICE_ON(1), UART_BOARD_RS232, &uiHandle) == KERNAL_DEVICE_SUCCESS);
	gpsShare->uiOpened = uiHandle;
	SHARE_CHECK(KernalDeviceControl(uiHandle, UART_BOARD_GET_LINES, 0, &uiLines) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(ShareWaitFor(&gpsShare->uiGo, 1, SHARE_CHILD_TICKS));
	return 0;
}


static int ShareVIAOpen(void)
{
	uint32	uiFitted;
	uint16	uiHandle;

	SHARE_CHECK(KernalDeviceOpen(VIA_BOARD_MANUFACTURER, VIA_BOARD_NAME, KERNAL_DEVICE_ON(1), VIA_BOARD_AB, &uiHandle) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(gpsShare->uiWaiting == 1);
	gpsShare->uiOther = uiHandle;
	SHARE_CHECK(ShareWaitFor(&gpsShare->uiOpened, 1, SHARE_CHILD_TICKS));
	SHARE_CHECK(KernalDeviceControl(uiHandle, VIA_BOARD_GET_FITTED, 0, &uiFitted) == KERNAL_DEVICE_SUCCESS);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// SHARE_VBLANK: the wait is made on the board's processor, not asked
// again (KernalForwardWait): asked again it would begin each time.
//
//////////////////////////////////////////////////////////////////////////
static int ShareVBlank(void)
{
	uint16	uiHandle;

	SHARE_CHECK(KernalDeviceOpen(VIDEO_BOARD_MANUFACTURER, VIDEO_BOARD_NAME, 0, VIDEO_BOARD_PIXELS, &uiHandle) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(KernalDeviceControl(uiHandle, VIDEO_BOARD_SET_MODE, VIDEO_MODE_320_240, NULL) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(KernalDeviceWait(uiHandle, VIDEO_WAIT_VBLANK, SHARE_UART_TICKS) == KERNAL_DEVICE_SUCCESS);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// SHARE_TIME: a job is two writes of the coprocessor's memory, its run,
// wait and stop, and a read, each a call that a program on MPU1 has MPU0
// make, and the wait asked again each tick.
//
//////////////////////////////////////////////////////////////////////////
static int ShareTime(void)
{
	uint32	uiStart;
	uint16	i;

	if ((CCoprocessor::Allocate(gacShare, 1) != KERNAL_DEVICE_SUCCESS) || (ShareLoad(&gacShare[0]) != KERNAL_DEVICE_SUCCESS))
	{
		return SHARE_TIME_FAILED;
	}
	uiStart = KernalGetTicks();
	for (i = 0; i < SHARE_TIME_JOBS; i++)
	{
		if (ShareJob(&gacShare[0], i) != 0)
		{
			return SHARE_TIME_FAILED;
		}
	}
	return (int)(KernalGetTicks() - uiStart);
}


//////////////////////////////////////////////////////////////////////////
//
// SHARE_CALLS, on MPU1: a call that MPU0 makes for it waits for neither
// processor's next tick, while nothing else runs (Q4).  One that did took
// a whole tick, as this program asks straight after the last; the work is
// about two thirds of one (166 ticks for the 256, 2026-12-16).
//
//////////////////////////////////////////////////////////////////////////
static int ShareCalls(void)
{
	uint32	uiStart;
	uint16	uiState;
	uint16	i;

	SHARE_CHECK(CCoprocessor::Allocate(gacShare, 1) == KERNAL_DEVICE_SUCCESS);
	uiStart = KernalGetTicks();
	for (i = 0; i < SHARE_NUM_CALLS; i++)
	{
		SHARE_CHECK(gacShare[0].State(&uiState) == KERNAL_DEVICE_SUCCESS);
	}
	uiStart = KernalGetTicks() - uiStart;
	printf("%d calls from MPU1: %d ticks\n", SHARE_NUM_CALLS, (int)uiStart);
	SHARE_CHECK(uiStart < SHARE_CALLS_TICKS);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// How many of the first uiCount of gacShare have a handle of their own.
//
//////////////////////////////////////////////////////////////////////////
static uint16 ShareDistinct(uint16 uiCount)
{
	uint16	uiDistinct;
	uint16	i;
	uint16	j;

	uiDistinct = 0;
	for (i = 0; i < uiCount; i++)
	{
		for (j = 0; (j < i) && (gacShare[i].GetHandle() != gacShare[j].GetHandle()); j++)
		{
		}
		uiDistinct += (j == i) ? 1 : 0;
	}
	return uiDistinct;
}


static void ShareCloseAll(void)
{
	uint16	i;

	for (i = 0; i < SHARE_MAX_UNITS; i++)
	{
		gacShare[i].Close();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// SHARE_THREE and SHARE_FOUR: uiCount coprocessors or none, the last of
// them run, and kept until the parent says to go on or ends the program.
//
//////////////////////////////////////////////////////////////////////////
static int ShareAllocate(uint16 uiCount, uint16 uiSecond)
{
	uint16	uiResult;
	int		iJob;

	gpsShare->auiHere[uiSecond] = 1;
	SHARE_CHECK(ShareWaitFor(&gpsShare->uiGo, 1, SHARE_CHILD_TICKS));
	uiResult = CCoprocessor::Allocate(gacShare, uiCount);
	iJob = 0;
	if (uiResult == KERNAL_DEVICE_SUCCESS)
	{
		iJob = (ShareDistinct(uiCount) != uiCount) ? __LINE__ : 0;
		if ((iJob == 0) && (ShareLoad(&gacShare[uiCount - 1]) != KERNAL_DEVICE_SUCCESS))
		{
			iJob = __LINE__;
		}
		if (iJob == 0)
		{
			iJob = ShareJob(&gacShare[uiCount - 1], uiSecond + 2);
		}
	}
	gpsShare->auiGot[uiSecond] = uiResult + 1;
	SHARE_CHECK(ShareWaitFor(&gpsShare->uiGo, 2, SHARE_CHILD_TICKS));
	return iJob;
}


//////////////////////////////////////////////////////////////////////////
//
// SHARE_ASK, and the parent's own: one board's four asked for in every
// way.
//
//////////////////////////////////////////////////////////////////////////
static int ShareAsk(void)
{
	uint16	auiHandles[SHARE_BOARD_UNITS];
	uint16	auiOpens[SHARE_MAX_OPENS];
	uint16	uiOpens;
	uint16	uiResult;
	uint16	i;

	//More than there are, which waiting won't help.
	SHARE_CHECK(CCoprocessor::Allocate(gacShare, SHARE_BOARD_UNITS + 1) == KERNAL_DEVICE_NOT_FOUND);
	SHARE_CHECK(CCoprocessor::Allocate(gacShare, SHARE_MAX_UNITS + 1) == KERNAL_DEVICE_NOT_FOUND);
	SHARE_CHECK(KernalDeviceAllocate(COPROCESSOR_BOARD_MANUFACTURER, "No Board", 0, 1, auiHandles) == KERNAL_DEVICE_NOT_FOUND);

	//Nobody's after a call that failed: all four can be had.
	SHARE_CHECK(KernalDeviceAllocate(COPROCESSOR_BOARD_MANUFACTURER, COPROCESSOR_BOARD_NAME, 0, 0, auiHandles) == KERNAL_DEVICE_BAD_ARGUMENT);
	SHARE_CHECK(KernalDeviceAllocate(COPROCESSOR_BOARD_MANUFACTURER, COPROCESSOR_BOARD_NAME, 0, SHARE_BOARD_UNITS, SHARE_NOWHERE) == KERNAL_DEVICE_BAD_ARGUMENT);
	SHARE_CHECK(CCoprocessor::Allocate(gacShare, SHARE_BOARD_UNITS) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(ShareDistinct(SHARE_BOARD_UNITS) == SHARE_BOARD_UNITS);
	SHARE_CHECK(CCoprocessor::Allocate(&gacShare[SHARE_BOARD_UNITS], 1) == KERNAL_DEVICE_IN_USE);
	ShareCloseAll();

	//The program's own aren't given to it again, though opening one by its number gives it that one again.
	SHARE_CHECK(CCoprocessor::Allocate(gacShare, 2) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(CCoprocessor::Allocate(gacShare, 2) == KERNAL_DEVICE_IN_USE);
	SHARE_CHECK(CCoprocessor::Allocate(&gacShare[2], 3) == KERNAL_DEVICE_IN_USE);
	SHARE_CHECK(CCoprocessor::Allocate(&gacShare[2], 2) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(ShareDistinct(SHARE_BOARD_UNITS) == SHARE_BOARD_UNITS);
	SHARE_CHECK(gacShare[SHARE_BOARD_UNITS].Open(0, 3) == KERNAL_DEVICE_SUCCESS);
	ShareCloseAll();

	//Too few handles left for three, and the two that were taken are given back.
	uiResult = KERNAL_DEVICE_SUCCESS;
	for (uiOpens = 0; uiOpens < SHARE_MAX_OPENS; uiOpens++)
	{
		uiResult = KernalDeviceOpen(COPROCESSOR_BOARD_MANUFACTURER, COPROCESSOR_BOARD_NAME, 0, 0, &auiOpens[uiOpens]);
		if (uiResult != KERNAL_DEVICE_SUCCESS)
		{
			break;
		}
	}
	SHARE_CHECK((uiResult == KERNAL_DEVICE_NO_HANDLES) && (uiOpens > 2));
	for (i = 0; i < 2; i++)
	{
		uiOpens--;
		SHARE_CHECK(KernalDeviceClose(auiOpens[uiOpens]) == KERNAL_DEVICE_SUCCESS);
	}
	SHARE_CHECK(CCoprocessor::Allocate(gacShare, 3) == KERNAL_DEVICE_NO_HANDLES);
	SHARE_CHECK(CCoprocessor::Allocate(gacShare, 2) == KERNAL_DEVICE_SUCCESS);
	ShareCloseAll();
	while (uiOpens > 0)
	{
		uiOpens--;
		SHARE_CHECK(KernalDeviceClose(auiOpens[uiOpens]) == KERNAL_DEVICE_SUCCESS);
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// A copy of this program started on uiProcessor to do uiMode: its ID, 0
// if it couldn't start.
//
//////////////////////////////////////////////////////////////////////////
static uint16 ShareStart(uint16 uiMode, uint16 uiProcessor)
{
	uint16	uiProgram;

	if (KernalStartProgram(SHARE_PATH, KernalNumberArguments((uint16)(uiMode | ((uint16)guiShareBlock << 8)), gszArguments), KERNAL_START_SHARE | KERNAL_START_ON(uiProcessor), &uiProgram) != KERNAL_RESULT_SUCCESS)
	{
		return 0;
	}
	return uiProgram;
}


//////////////////////////////////////////////////////////////////////////
//
// The exit code of uiProgram, which ends within SHARE_CHILD_TICKS; the
// line here if it doesn't.
//
//////////////////////////////////////////////////////////////////////////
static int ShareExit(uint16 uiProgram)
{
	uint16	uiExitCode;

	SHARE_CHECK(uiProgram != 0);
	SHARE_CHECK(KernalWaitForProgram(uiProgram, SHARE_CHILD_TICKS, &uiExitCode) == KERNAL_RESULT_EXITED);
	return (int)uiExitCode;
}


static int ShareRun(uint16 uiMode, uint16 uiProcessor)
{
	return ShareExit(ShareStart(uiMode, uiProcessor));
}


//////////////////////////////////////////////////////////////////////////
//
// W10: a coprocessor is the program's that opened it, whichever processor
// each runs on: another's open is refused, and the first's goes on.
//
//////////////////////////////////////////////////////////////////////////
static int ShareCheckOwner(uint16 uiFirst, uint16 uiSecond)
{
	uint16	uiProgram;
	int		iTried;

	memset(gpsShare, 0, sizeof(SShareBlock));
	uiProgram = ShareStart(SHARE_HOLD, uiFirst);
	SHARE_CHECK(uiProgram != 0);
	if (!ShareWaitFor(&gpsShare->uiReady, 1, SHARE_CHILD_TICKS))
	{
		return ShareExit(uiProgram);
	}
	iTried = ShareRun(SHARE_TRY, uiSecond);
	gpsShare->uiGo = 1;
	SHARE_CHECK(ShareExit(uiProgram) == 0);
	SHARE_CHECK(iTried == KERNAL_DEVICE_IN_USE);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// W11 and W12: while a program on uiFirst waits for coprocessor 0, one on
// uiSecond does uiMode (SHARE_USE or SHARE_FILE).  The first is then
// ended in its wait, and coprocessor 0 is another program's to open soon
// after (*piEnded is 0 or the line of the check that failed).
//
//////////////////////////////////////////////////////////////////////////
static int ShareCheckWait(uint16 uiMode, uint16 uiFirst, uint16 uiSecond, int* piEnded)
{
	uint16	uiProgram;
	int		iResult;
	int		iTried;
	int		i;

	*piEnded = 0;
	memset(gpsShare, 0, sizeof(SShareBlock));
	uiProgram = ShareStart(SHARE_WAIT, uiFirst);
	SHARE_CHECK(uiProgram != 0);
	if (!ShareWaitFor(&gpsShare->uiWaiting, 1, SHARE_CHILD_TICKS))
	{
		return ShareExit(uiProgram);
	}
	KernalSleep(SHARE_SETTLE_TICKS);
	iResult = ShareRun(uiMode, uiSecond);

	KernalEndProgram(uiProgram);
	ShareExit(uiProgram);
	iTried = KERNAL_DEVICE_IN_USE;
	for (i = 0; (i < KERNAL_DEVICE_TICKS_PER_SECOND) && (iTried == KERNAL_DEVICE_IN_USE); i++)
	{
		iTried = gacShare[0].Open(0, 0);
		KernalSleep(1);
	}
	gacShare[0].Close();
	if (iTried != KERNAL_DEVICE_SUCCESS)
	{
		*piEnded = __LINE__;
	}
	return iResult;
}


//////////////////////////////////////////////////////////////////////////
//
// W15: a program opening a board whose calls another keeps waiting isn't
// given the handle a third has been given meanwhile.
//
//////////////////////////////////////////////////////////////////////////
static int ShareCheckHandles(void)
{
	uint16	uiWaits;
	uint16	uiOpens;
	uint16	uiOthers;
	int		iOpens;
	int		iOthers;

	memset(gpsShare, 0, sizeof(SShareBlock));
	uiWaits = ShareStart(SHARE_UART_WAIT, 1);
	SHARE_CHECK(uiWaits != 0);
	if (!ShareWaitFor(&gpsShare->uiWaiting, 1, SHARE_CHILD_TICKS))
	{
		return ShareExit(uiWaits);
	}
	KernalSleep(SHARE_SETTLE_TICKS);
	uiOpens = ShareStart(SHARE_UART_OPEN, 1);
	KernalSleep(SHARE_SETTLE_TICKS);
	uiOthers = ShareStart(SHARE_VIA_OPEN, 1);
	iOthers = ShareExit(uiOthers);
	gpsShare->uiGo = 1;
	iOpens = ShareExit(uiOpens);
	SHARE_CHECK(ShareExit(uiWaits) == 0);
	SHARE_CHECK(gpsShare->uiOpened != gpsShare->uiOther);
	return (iOthers != 0) ? iOthers : iOpens;
}


//////////////////////////////////////////////////////////////////////////
//
// uiCount coprocessors soon: a program that had some has just ended.
//
//////////////////////////////////////////////////////////////////////////
static uint16 ShareAllocateSoon(uint16 uiCount)
{
	uint16	uiResult;
	uint16	i;

	uiResult = KERNAL_DEVICE_IN_USE;
	for (i = 0; (i < KERNAL_DEVICE_TICKS_PER_SECOND) && (uiResult == KERNAL_DEVICE_IN_USE); i++)
	{
		uiResult = CCoprocessor::Allocate(gacShare, uiCount);
		KernalSleep(1);
	}
	ShareCloseAll();
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Two programs allocate at once, uiMode (SHARE_THREE or SHARE_FOUR) of a
// machine's uiUnits: both are given theirs, or one is and the other has
// none, so that what is left can still be had.  One that has some is
// ended, and gives them back.
//
//////////////////////////////////////////////////////////////////////////
static int ShareCheckAllocate(uint16 uiMode, uint16 uiUnits, uint16 uiFirst, uint16 uiSecond)
{
	uint16	auiPrograms[2];
	uint16	uiCount;
	uint16	uiGiven;
	uint16	uiEnded;
	uint16	uiLeft;
	uint16	i;

	uiCount = (uiMode == SHARE_THREE) ? 3 : SHARE_BOARD_UNITS;
	memset(gpsShare, 0, sizeof(SShareBlock));
	auiPrograms[0] = ShareStart(uiMode, uiFirst);
	auiPrograms[1] = ShareStart(uiMode | SHARE_SECOND, uiSecond);
	for (i = 0; i < 2; i++)
	{
		SHARE_CHECK(ShareWaitFor(&gpsShare->auiHere[i], 1, SHARE_CHILD_TICKS));
	}
	gpsShare->uiGo = 1;
	uiGiven = 0;
	uiEnded = 0;
	for (i = 0; i < 2; i++)
	{
		SHARE_CHECK(ShareWaitFor(&gpsShare->auiGot[i], 1, SHARE_CHILD_TICKS));
		if (gpsShare->auiGot[i] == KERNAL_DEVICE_SUCCESS + 1)
		{
			uiGiven++;
			uiEnded = i;
		}
		else
		{
			SHARE_CHECK(gpsShare->auiGot[i] == KERNAL_DEVICE_IN_USE + 1);
		}
	}
	SHARE_CHECK(uiGiven == ((uiUnits >= 2 * uiCount) ? 2 : 1));
	uiLeft = uiUnits - uiGiven * uiCount;
	SHARE_CHECK(CCoprocessor::Allocate(gacShare, uiLeft + 1) == KERNAL_DEVICE_IN_USE);
	if (uiLeft > 0)
	{
		SHARE_CHECK(CCoprocessor::Allocate(gacShare, uiLeft) == KERNAL_DEVICE_SUCCESS);
		ShareCloseAll();
	}

	KernalEndProgram(auiPrograms[uiEnded]);
	ShareExit(auiPrograms[uiEnded]);
	SHARE_CHECK(ShareAllocateSoon(uiLeft + uiCount) == KERNAL_DEVICE_SUCCESS);
	gpsShare->uiGo = 2;
	return ShareExit(auiPrograms[1 - uiEnded]);
}


//////////////////////////////////////////////////////////////////////////
//
// SHARE_MAP on uiProcessor, ended with coprocessor 0 mapped: it is free
// again soon, loads and runs.
//
//////////////////////////////////////////////////////////////////////////
static int ShareCheckMap(uint16 uiProcessor)
{
	uint16	uiProgram;
	int		iResult;

	memset(gpsShare, 0, sizeof(SShareBlock));
	uiProgram = ShareStart(SHARE_MAP, uiProcessor);
	SHARE_CHECK(uiProgram != 0);
	if (!ShareWaitFor(&gpsShare->uiReady, 1, SHARE_CHILD_TICKS))
	{
		return ShareExit(uiProgram);
	}
	KernalEndProgram(uiProgram);
	ShareExit(uiProgram);
	SHARE_CHECK(ShareAllocateSoon(SHARE_BOARD_UNITS) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(gacShare[0].Open(0, 0) == KERNAL_DEVICE_SUCCESS);
	iResult = (ShareLoad(&gacShare[0]) == KERNAL_DEVICE_SUCCESS) ? ShareJob(&gacShare[0], 4) : __LINE__;
	gacShare[0].Close();
	return iResult;
}


//////////////////////////////////////////////////////////////////////////
//
// A check's line: 0, or the line of what failed (a child's or this
// program's).  uiFailed if it did.
//
//////////////////////////////////////////////////////////////////////////
static uint16 ShareSay(const char* szCheck, uint16 uiFirst, uint16 uiSecond, int iResult, uint16 uiFailed)
{
	printf("%s %u %u: %d\n", szCheck, (unsigned int)uiFirst, (unsigned int)uiSecond, iResult);
	return (iResult == 0) ? 0 : uiFailed;
}


static uint16 ShareCheckPair(uint16 uiFirst, uint16 uiSecond)
{
	uint16	uiFailed;
	int		iResult;
	int		iEnded;

	uiFailed = ShareSay("Owner", uiFirst, uiSecond, ShareCheckOwner(uiFirst, uiSecond), SHARE_FAILED_OWNER);
	iResult = ShareCheckWait(SHARE_USE, uiFirst, uiSecond, &iEnded);
	uiFailed |= ShareSay("Use", uiFirst, uiSecond, iResult, SHARE_FAILED_USE);
	uiFailed |= ShareSay("Ended", uiFirst, uiSecond, iEnded, SHARE_FAILED_ENDED);
	iResult = ShareCheckWait(SHARE_FILE, uiFirst, uiSecond, &iEnded);
	uiFailed |= ShareSay("File", uiFirst, uiSecond, iResult, SHARE_FAILED_FILE);
	uiFailed |= ShareSay("Ended", uiFirst, uiSecond, iEnded, SHARE_FAILED_ENDED);
	return uiFailed;
}


//////////////////////////////////////////////////////////////////////////
//
// The start up program: argument uiMode's checks.
//
//////////////////////////////////////////////////////////////////////////
static int ShareChecks(uint16 uiMode)
{
	uint16	uiFailed;
	uint16	uiProcessor;
	int		iTicks;

	gpsShare = (SShareBlock*)SHARE_PARENT_BANK;
	if (KernalShareBanks(gpsShare, 1, &guiShareBlock) != KERNAL_RESULT_SUCCESS)
	{
		return SHARE_FAILED_SET_UP;
	}
	if (uiMode == SHARE_SMALL)
	{
		return ShareCheckPair(0, 0);
	}
	if (uiMode == SHARE_TWO_BOARDS)
	{
		uiFailed = ShareSay("Two boards", 1, 1, ShareCheckAllocate(SHARE_FOUR, SHARE_MAX_UNITS, 1, 1), SHARE_FAILED_ALLOCATE);
		uiFailed |= ShareSay("Two boards", 0, 1, ShareCheckAllocate(SHARE_FOUR, SHARE_MAX_UNITS, 0, 1), SHARE_FAILED_ALLOCATE);
		return uiFailed;
	}
	uiFailed = ShareCheckPair(1, 1);
	uiFailed |= ShareCheckPair(0, 1);
	uiFailed |= ShareCheckPair(1, 0);
	uiFailed |= ShareSay("Handles", 1, 1, ShareCheckHandles(), SHARE_FAILED_HANDLE);
	uiFailed |= ShareSay("Ask", 0, 0, ShareAsk(), SHARE_FAILED_ASK);
	uiFailed |= ShareSay("Ask", 1, 1, ShareRun(SHARE_ASK, 1), SHARE_FAILED_ASK);
	uiFailed |= ShareSay("Allocate", 0, 0, ShareCheckAllocate(SHARE_THREE, SHARE_BOARD_UNITS, 0, 0), SHARE_FAILED_ALLOCATE);
	uiFailed |= ShareSay("Allocate", 1, 1, ShareCheckAllocate(SHARE_THREE, SHARE_BOARD_UNITS, 1, 1), SHARE_FAILED_ALLOCATE);
	uiFailed |= ShareSay("Allocate", 0, 1, ShareCheckAllocate(SHARE_THREE, SHARE_BOARD_UNITS, 0, 1), SHARE_FAILED_ALLOCATE);
	for (uiProcessor = 0; uiProcessor < 2; uiProcessor++)
	{
		iTicks = ShareRun(SHARE_TIME, uiProcessor);
		uiFailed |= ShareSay("Time", uiProcessor, uiProcessor, iTicks & SHARE_TIME_FAILED, SHARE_FAILED_USE);
		printf("%d jobs from MPU%u: %d ticks\n", SHARE_TIME_JOBS, (unsigned int)uiProcessor, iTicks);
		uiFailed |= ShareSay("Map", uiProcessor, uiProcessor, ShareCheckMap(uiProcessor), SHARE_FAILED_MAP);
	}
	uiFailed |= ShareSay("Calls", 1, 1, ShareRun(SHARE_CALLS, 1), SHARE_FAILED_CALLS);
	uiFailed |= ShareSay("VBlank", 1, 1, ShareRun(SHARE_VBLANK, 1), SHARE_FAILED_VBLANK);
	return uiFailed;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(int argc, char** argv)
{
	uint16	uiArgument;
	uint16	uiSecond;
	uint16	i;

	for (i = 0; i < SHARE_MAX_UNITS; i++)
	{
		gacShare[i].Init();
	}
	uiArgument = KernalArgumentNumber(argc, argv);
	guiShareBlock = (uint8)(uiArgument >> 8);
	uiSecond = (uiArgument & SHARE_SECOND) ? 1 : 0;
	uiArgument &= SHARE_SECOND - 1;
	if (uiArgument <= SHARE_TWO_BOARDS)
	{
		return ShareChecks(uiArgument);
	}

	if (uiArgument == SHARE_ASK)
	{
		return ShareAsk();
	}

	gpsShare = (SShareBlock*)SHARE_CHILD_BANK;
	SHARE_CHECK(KernalMapShared(guiShareBlock, gpsShare) == KERNAL_RESULT_SUCCESS);
	switch (uiArgument)
	{
	case SHARE_HOLD:
		return ShareHold();
	case SHARE_TRY:
		return gacShare[0].Open(0, 0);
	case SHARE_WAIT:
		return ShareWait();
	case SHARE_USE:
		return ShareUse();
	case SHARE_FILE:
		return ShareFile();
	case SHARE_UART_WAIT:
		return ShareUARTWait();
	case SHARE_UART_OPEN:
		return ShareUARTOpen();
	case SHARE_VIA_OPEN:
		return ShareVIAOpen();
	case SHARE_VBLANK:
		return ShareVBlank();
	case SHARE_TIME:
		return ShareTime();
	case SHARE_CALLS:
		return ShareCalls();
	case SHARE_MAP:
		return ShareMap();
	case SHARE_THREE:
		return ShareAllocate(3, uiSecond);
	case SHARE_FOUR:
		return ShareAllocate(SHARE_BOARD_UNITS, uiSecond);
	}
	return __LINE__;
}

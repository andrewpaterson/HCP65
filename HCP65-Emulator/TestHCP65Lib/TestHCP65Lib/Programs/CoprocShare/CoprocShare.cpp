//share.exe, TestHCP65KernalCoprocessorShare's program (TestHCP65KernalCoprocessor.cpp): several programs sharing the
//Coprocessor Boards (Kernal/BlitterSharingPlan.txt part B).  Run as the start up program it starts copies of itself on
//the processors a check names, which do as the low byte of their argument says (SHARE_*, their shared block in the high
//byte), and prints a line for each check.  It exits with the checks that failed, SHARE_FAILED_*, 0 if none did.
//Argument 0: the Small Mainboard's checks, both programs on MPU0.
//Argument 1: Mainboard Full's, the programs on MPU1, or one there and one on MPU0.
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
#define SHARE_HOLD				2		//Opens coprocessor 0, loads it, waits to be told to go on and runs a job.
#define SHARE_TRY				3		//Exits with what opening coprocessor 0 gives.
#define SHARE_WAIT				4		//Opens coprocessor 0 and waits SHARE_WAIT_TICKS for a touch that doesn't come.
#define SHARE_USE				5		//Opens coprocessor 1, loads it and runs a job, all while the other still waits.
#define SHARE_FILE				6		//Asks a file's size while the other still waits.
#define SHARE_UART_WAIT			7		//Opens MPU1's TTL port and waits SHARE_UART_TICKS for what doesn't come.
#define SHARE_UART_OPEN			8		//Opens MPU1's RS232 port, sleeping while the other waits, and uses its handle.
#define SHARE_VIA_OPEN			9		//Opens MPU1's VIA Board meanwhile, and uses its handle once the RS232 port is open.
#define SHARE_VBLANK			10		//Waits on MPU0's Video Board, whose wait is for what comes after it begins.

#define SHARE_FAILED_OWNER		0x01	//Two programs had one coprocessor.
#define SHARE_FAILED_USE		0x02	//A wait held up another program's use of the board's other coprocessors.
#define SHARE_FAILED_FILE		0x04	//A wait held up another program's calls to MPU0.
#define SHARE_FAILED_ENDED		0x08	//A program ended in a wait kept its coprocessor.
#define SHARE_FAILED_HANDLE		0x10	//One handle was given to two programs.
#define SHARE_FAILED_VBLANK		0x20	//A wait on MPU0's Video Board for its next vertical blank wasn't over.
#define SHARE_FAILED_SET_UP		0x8000	//The checks couldn't be run.

#define SHARE_WAIT_TICKS		1024	//Four seconds: far longer than what the other does meanwhile.
#define SHARE_UART_TICKS		256
#define SHARE_JOB_TICKS			(KERNAL_DEVICE_TICKS_PER_SECOND * 4)
#define SHARE_CHILD_TICKS		(KERNAL_DEVICE_TICKS_PER_SECOND * 12)	//The most a child takes.
#define SHARE_SETTLE_TICKS		16		//For a child that said it is about to sleep to be asleep.

#define SHARE_CHECK(bTrue)		if (!(bTrue)) { return __LINE__; }


//The block the parent and its children share: each word is written by one of them.
struct SShareBlock
{
	volatile uint16	uiReady;		//SHARE_HOLD: coprocessor 0 is its, and loaded.
	volatile uint16	uiGo;			//The parent: go on.
	volatile uint16	uiWaiting;		//SHARE_WAIT and SHARE_UART_WAIT: 1 as the wait starts, 2 when it is over.
	volatile uint16	uiOpened;		//SHARE_UART_OPEN: its handle.
	volatile uint16	uiOther;		//SHARE_VIA_OPEN: its handle.
};


static CCoprocessor		gcShare;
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
// The coprocessor the program has open (stopped, coproc.cop loaded) given
// A and the identity to multiply, and what comes back checked: A.
// 0 or the line of the check that failed.
//
//////////////////////////////////////////////////////////////////////////
static int ShareJob(int32 iSeed)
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
	SHARE_CHECK(gcShare.WriteJob(offsetof(SCoprocTestJob, aiA), gsShareJob.aiA, sizeof(gsShareJob.aiA) * 2) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(gcShare.WriteJob(offsetof(SCoprocTestJob, uiFirstRow), &gsShareJob.uiFirstRow, sizeof(uint16) * 2) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(gcShare.Start(COPROC_TEST_MULTIPLY) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(gcShare.Finish(SHARE_JOB_TICKS) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(gcShare.ReadJob(0, &gsShareJob, sizeof(gsShareJob)) == KERNAL_DEVICE_SUCCESS);
	for (i = 0; i < COPROC_TEST_SIZE * COPROC_TEST_SIZE; i++)
	{
		SHARE_CHECK(gsShareJob.aiC[i] == iSeed * (i + 1) - 7);
	}
	return 0;
}


static uint16 ShareLoad(void)
{
	return gcShare.Load(SHARE_PROGRAM, COPROC_TEST_ID, COPROC_TEST_VERSION, sizeof(SCoprocTestJob), SHARE_JOB_TICKS);
}


//////////////////////////////////////////////////////////////////////////
//
// SHARE_HOLD: coprocessor 0 is this program's until it has run a job.
//
//////////////////////////////////////////////////////////////////////////
static int ShareHold(void)
{
	SHARE_CHECK(gcShare.Open(0, 0) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(ShareLoad() == KERNAL_DEVICE_SUCCESS);
	gpsShare->uiReady = 1;
	SHARE_CHECK(ShareWaitFor(&gpsShare->uiGo, 1, SHARE_CHILD_TICKS));
	return ShareJob(5);
}


//////////////////////////////////////////////////////////////////////////
//
// SHARE_WAIT: its coprocessor is held in reset, so the wait lasts until
// its time is up or the program is ended.
//
//////////////////////////////////////////////////////////////////////////
static int ShareWait(void)
{
	SHARE_CHECK(gcShare.Open(0, 0) == KERNAL_DEVICE_SUCCESS);
	gpsShare->uiWaiting = 1;
	SHARE_CHECK(gcShare.Wait(SHARE_WAIT_TICKS) == KERNAL_DEVICE_TIMEOUT);
	gpsShare->uiWaiting = 2;
	return 0;
}


static int ShareUse(void)
{
	int		iResult;

	SHARE_CHECK(gcShare.Open(0, 1) == KERNAL_DEVICE_SUCCESS);
	SHARE_CHECK(ShareLoad() == KERNAL_DEVICE_SUCCESS);
	iResult = ShareJob(9);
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
		iTried = gcShare.Open(0, 0);
		KernalSleep(1);
	}
	gcShare.Close();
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

	gpsShare = (SShareBlock*)SHARE_PARENT_BANK;
	if (KernalShareBanks(gpsShare, 1, &guiShareBlock) != KERNAL_RESULT_SUCCESS)
	{
		return SHARE_FAILED_SET_UP;
	}
	if (uiMode == SHARE_SMALL)
	{
		return ShareCheckPair(0, 0);
	}
	uiFailed = ShareCheckPair(1, 1);
	uiFailed |= ShareCheckPair(0, 1);
	uiFailed |= ShareCheckPair(1, 0);
	uiFailed |= ShareSay("Handles", 1, 1, ShareCheckHandles(), SHARE_FAILED_HANDLE);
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

	gcShare.Init();
	uiArgument = KernalArgumentNumber(argc, argv);
	guiShareBlock = (uint8)(uiArgument >> 8);
	uiArgument &= 0xFF;
	if (uiArgument <= SHARE_FULL)
	{
		return ShareChecks(uiArgument);
	}

	gpsShare = (SShareBlock*)SHARE_CHILD_BANK;
	SHARE_CHECK(KernalMapShared(guiShareBlock, gpsShare) == KERNAL_RESULT_SUCCESS);
	switch (uiArgument)
	{
	case SHARE_HOLD:
		return ShareHold();
	case SHARE_TRY:
		return gcShare.Open(0, 0);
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
	}
	return __LINE__;
}

//print.exe, TestHCP65KernalPrint's program: Libc65's stdout under the kernal (HCP65-IDE's TestBaseLibOnHCP65Plan.txt
//T3), which the test reads back from the UART Board's TTL port.  Lines of printf, puts and putchar; one longer than
//Libc65's line, which goes in two calls; one to stderr; and one with no newline, which goes when the program ends.
//With argument 1 it fails a check instead (T5): a line, one not ended, then BaseLib's BREAK(), Libc65's __Break.
//With argument 2 it fails one as TestLib's do (question 11): it goes on, unless a debugger watches, and exits with 2.
//With argument 3 it multiplies, through the maths tables (it is linked with them), and says if the products are right:
//STARTUP.TXT's program with no INIT before it, its UserStart has had the kernal load them (question 10).
//With argument 4 it ends with quick_exit(4) (CommonLibraries Cpp14CompliancePlan.txt D1 j): the at_quick_exit
//functions run, the last registered first, and the last of them leaves a line not ended, which _Exit writes; neither
//the atexit function nor the global's destructor runs.
//With argument 5 it works without the kernal, profiled by TestHCP65KernalProfile (HCP65-IDE's NextIDEWork.txt item 17
//step 3): PrintProfileWork calls PrintProfileFib(10) (177 calls, recursive) and PrintProfileLeaf 50 times, and the
//program ends with 5.
//With argument 6 it lists the boards (KernalDeviceInfo), a line each: the processor and socket, the name, the units
//and the driver file, as TestHCP65KernalFull reads them (Kernal/MultiprocessingPlan.txt C5: one list for the machine).
//With argument 7 it lists them, then runs itself with argument 8 on MPU1 and on MPU2 (C1), one after the other, and
//says what each start and wait gave: on a satellite, 8 reads its own size through MPU0 and ends with 8 if it found it
//and time() gave MPU0's clock's time (Kernal/ClockPlan.txt: the emulated clock starts at 2026-01-01).
//With argument 15 it prints its argc, then each of its argv in brackets, on a line, and ends with 15
//(DRGView/DRGViewPlan.txt G2: the command line the kernal gave it, split by Libc65 before main).
//With argument 16 and a local date and time after it (YYYY-MM-DD hh:mm, as the shell's date set it), it prints its
//own, from time() and localtime, and ends with 16 if they agree (its time in that minute or the next), else 70
//(Kernal/HCP65CleanupPlan1.txt T14).
//With argument 17 it prints the clock rate the kernal measured (KernalGetClockRate) and ends with 17.
//With argument 18 and two files after it, it opens both for writing, puts a line on the card in the first and nothing
//in the second, and sleeps with them open until it is ended: TestHCP65KernalShell's files in use.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "HCP65User.h"
#include "HCP65UARTBoard.h"


extern "C" void	__Break(void) noexcept;
extern "C" void	__BreakGoesOnUnwatched(bool bGoOn) noexcept;


#define PRINT_PLACED		5				//PrintPlaced's programs,
#define PRINT_PLACED_SLEEP	2560			//which sleep ten seconds unless they are ended,
#define PRINT_PLACED_SETTLE	16				//and the ticks each is given to go to sleep before the next starts.
#define PRINT_FIRST_BANK	0xF80000		//PrintShared's blocks: MPU0's maps its own here and MPU1's program the other,
#define PRINT_SECOND_BANK	0xE00000		//and the other way round here.
#define PRINT_OTHER_ID		128				//In MPU0's block: the ID of MPU1's program's block,
#define PRINT_GO			129				//and not 0 once MPU0 has read it.
#define PRINT_POLLS			2560			//The most ticks either waits for the other.
#define PRINT_CONSOLE_WAIT	512				//PrintConsoleChild's wait on the console's input, in ticks,
#define PRINT_CONSOLE_GIVE	64				//and when PrintConsole gives it the console.
#define PRINT_IMAGE_SIDE	4				//PrintConsoleChild's images.
#define PRINT_LEFT_OPEN	"\\left.txt"		//print.exe 8 on MPU1 leaves it open (PrintOnBoards).
#define PRINT_LEFT_TEXT	"Left open"
#define PRINT_PATH	"\\print.exe"		//Where TestHCP65Kernal puts it (TEST_HCP65_PRINT_PATH).
#define PRINT_HELD_SLEEP	0x100000		//PrintHoldFiles' sleep, in ticks: longer than the test.
#define PRINT_CLOCK_START	1767225600LL	//2026-01-01 00:00:00 UTC, where the tests' emulated clock starts.


static bool	gbQuickExit = false;


//A global whose destructor prints once argument 4 has asked: quick_exit doesn't run it.
struct SPrintDestroyed
{
	~SPrintDestroyed()
	{
		if (gbQuickExit)
		{
			printf("Destroyed\n");
		}
	}
};
static SPrintDestroyed	gsPrintDestroyed;


static void PrintAtExit(void)
{
	printf("At exit\n");
}


static void PrintAtQuickExitFirst(void)
{
	fputs("Registered first, run last", stdout);
}


static void PrintAtQuickExitSecond(void)
{
	printf("Registered second, run first\n");
}


static uint16	guiArgument;	//The program's argument, a number (KernalArgumentNumber).
static char		gszArguments[KERNAL_NUMBER_ARGUMENTS];	//A number as the arguments of a program it runs (KernalNumberArguments).


//Products of 16 bit numbers, the runtime's multiply (the maths tables' MULT), against shifts and adds.
static bool PrintProductsRight(void)
{
	uint16	uiX;
	uint16	uiA;
	uint16	uiB;
	uint16	uiShift;
	uint32	uiSum;
	uint32	uiAdd;
	int		i;

	uiX = (uint16)(guiArgument + 0x1234);
	for (i = 0; i < 200; i++)
	{
		uiX ^= (uint16)(uiX << 7);
		uiX ^= (uint16)(uiX >> 9);
		uiX ^= (uint16)(uiX << 8);
		uiA = uiX;
		uiB = (uint16)((uiX >> 5) ^ (uiX << 3));
		uiSum = 0;
		uiAdd = uiA;
		for (uiShift = uiB; uiShift != 0; uiShift >>= 1)
		{
			if (uiShift & 1)
			{
				uiSum += uiAdd;
			}
			uiAdd <<= 1;
		}
		if ((uint32)uiA * uiB != uiSum)
		{
			return false;
		}
	}
	return true;
}


//Argument 5's work: calls whose counts are known, none of them the kernal's.
__attribute__((noinline)) int PrintProfileFib(int n)
{
	if (n < 2)
	{
		return n;
	}
	return PrintProfileFib(n - 1) + PrintProfileFib(n - 2);
}


__attribute__((noinline)) int PrintProfileLeaf(int i)
{
	return (i * 3) ^ 0x55;
}


__attribute__((noinline)) int PrintProfileWork(void)
{
	int		iSum;
	int		i;

	iSum = PrintProfileFib(10);
	for (i = 0; i < 50; i++)
	{
		iSum += PrintProfileLeaf(i);
	}
	return iSum;
}


//////////////////////////////////////////////////////////////////////////
//
// Argument 7's runs of print.exe 8 on MPU1 and MPU2: a line each, the
// start's result, the program's ID (processor:ID), the wait's result and
// the exit code.
//
//////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////
//
// Writes szText to unit uiUnit of the uiIndex'th UART Board (C5: its
// processor's number above KERNAL_DEVICE_PROCESSOR_SHIFT), closing it if
// bClose.  The first call's result that wasn't KERNAL_DEVICE_SUCCESS, and
// the handle in *puiHandle.
//
//////////////////////////////////////////////////////////////////////////
static uint16 PrintToBoard(uint16 uiIndex, uint16 uiUnit, const char* szText, bool bClose, uint16* puiHandle)
{
	uint32	uiDone;
	uint16	uiResult;

	*puiHandle = 0;
	uiResult = KernalDeviceOpen(UART_BOARD_MANUFACTURER, UART_BOARD_NAME, uiIndex, uiUnit, puiHandle);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	uiDone = 0;
	uiResult = KernalDeviceWrite(*puiHandle, 0, szText, strlen(szText), &uiDone);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	if (uiDone != strlen(szText))
	{
		return KERNAL_DEVICE_FAILED;
	}
	return bClose ? KernalDeviceClose(*puiHandle) : KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// print.exe 8 on MPUn (n in bits 8 to 14 of the argument, bit 15 set if
// MPU1's ran first): its size, read
// through MPU0 (C4), then a line to MPU0's UART Board's RS232 port and one
// to MPU1's (C5; MPU2's goes through MPU0).  MPU1 leaves MPU0's port open,
// so MPU2 can open it only if MPU0 closed it when MPU1's process ended
// (C6); and MPU1 leaves a file it wrote open, whose size MPU2 then finds
// only if MPU0 closed it too (when MPU1's ran: the card keeps the file).  Exits with 8, 9 if it didn't find its size,
// 20 + the result of the first call to MPU0's board that failed, 40 +
// MPU1's, 60 + the file call's that failed, 60 if MPU2 found the wrong
// size, or 70 if time() didn't give MPU0's clock's time.
//
//////////////////////////////////////////////////////////////////////////
static int PrintOnBoards(uint16 uiProcessor, bool bAfterMPU1)
{
	char	szText[16];
	uint16	uiHandle;
	uint16	uiResult;
	uint32	uiDone;

	if (KernalFileSize(PRINT_PATH) == KERNAL_FILE_NOT_FOUND)
	{
		return 9;
	}
	if (uiProcessor == 1)
	{
		uiResult = KernalFileOpen(PRINT_LEFT_OPEN, KERNAL_FILE_WRITE | KERNAL_FILE_CREATE | KERNAL_FILE_TRUNCATE, &uiHandle);
		if (uiResult == KERNAL_RESULT_SUCCESS)
		{
			uiResult = KernalFileWriteHandle(uiHandle, PRINT_LEFT_TEXT, strlen(PRINT_LEFT_TEXT), &uiDone);
		}
		if (uiResult != KERNAL_RESULT_SUCCESS)
		{
			return 60 + uiResult;
		}
	}
	else if (bAfterMPU1 && (KernalFileSize(PRINT_LEFT_OPEN) != strlen(PRINT_LEFT_TEXT)))
	{
		return 60;
	}
	sprintf(szText, "MPU%u to MPU0\n", (unsigned int)uiProcessor);
	uiResult = PrintToBoard(0, UART_BOARD_RS232, szText, uiProcessor != 1, &uiHandle);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return 20 + uiResult;
	}
	sprintf(szText, "MPU%u to MPU1\n", (unsigned int)uiProcessor);
	uiResult = PrintToBoard(KERNAL_DEVICE_ON(1), UART_BOARD_RS232, szText, true, &uiHandle);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return 40 + uiResult;
	}

	//The clock is MPU0's: the time call is carried there.
	if (time(NULL) < PRINT_CLOCK_START)
	{
		return 70;
	}
	return 8;
}


static void PrintOnSatellites(void)
{
	uint16	uiProgram;
	uint16	uiResult;
	uint16	uiExitCode;
	uint16	uiProcessor;
	uint16	uiAfterMPU1;

	uiAfterMPU1 = 0;
	for (uiProcessor = 1; uiProcessor <= 2; uiProcessor++)
	{
		uiProgram = 0;
		uiExitCode = 0;
		uiResult = KernalStartProgram(PRINT_PATH, KernalNumberArguments((uint16)(8 | (uiProcessor << 8) | uiAfterMPU1), gszArguments), KERNAL_START_ON(uiProcessor), &uiProgram);
		if ((uiProcessor == 1) && (uiResult == KERNAL_RESULT_SUCCESS))
		{
			uiAfterMPU1 = 0x8000;
		}
		printf("MPU%u start %u as %u:%u", (unsigned int)uiProcessor, (unsigned int)uiResult,
			   (unsigned int)(uiProgram >> KERNAL_PROGRAM_PROCESSOR_SHIFT), (unsigned int)(uiProgram & 0xFF));
		if (uiResult == KERNAL_RESULT_SUCCESS)
		{
			uiResult = KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode);
			printf(", wait %u, exit %u", (unsigned int)uiResult, (unsigned int)uiExitCode);
		}
		printf("\n");
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0's line to MPU1's UART Board's TTL port (C5), and the handle MPU1
// gave it.
//
//////////////////////////////////////////////////////////////////////////
static void PrintToMPU1(void)
{
	uint16	uiHandle;
	uint16	uiResult;

	uiResult = PrintToBoard(KERNAL_DEVICE_ON(1), UART_BOARD_TTL, "MPU0 to MPU1\n", true, &uiHandle);
	printf("MPU1 TTL %u, handle %u\n", (unsigned int)uiResult, (unsigned int)uiHandle);
}


//////////////////////////////////////////////////////////////////////////
//
// print.exe 13 on MPU1 (C11): maps the shared block named in the
// argument's high byte, which MPU0's program shared, after trying where
// it can't (69 if that isn't refused), and writes what it read there
// after it; can't map it twice (68); shares a block of its own, writes in it and puts
// its ID in the first; when MPU0 has read it, writes in it again and
// exits with both mapped, so its end unmaps them.  Exits with 13, 70 +
// the map's result, 80 + the share's, or 90 if MPU0 didn't answer.
//
//////////////////////////////////////////////////////////////////////////
static int PrintSharedChild(uint8 uiShared)
{
	volatile char*	pcFirst;
	volatile char*	pcSecond;
	uint8			uiOther;
	uint16			uiResult;
	int				i;

	pcFirst = (volatile char*)PRINT_SECOND_BANK;
	pcSecond = (volatile char*)PRINT_FIRST_BANK;
	if (KernalMapShared(uiShared, (void*)KERNAL_HEAP_END) != KERNAL_RESULT_BAD_ADDRESS)
	{
		return 69;
	}
	uiResult = KernalMapShared(uiShared, (void*)pcFirst);
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		return 70 + uiResult;
	}
	if (KernalMapShared(uiShared, (void*)pcSecond) != KERNAL_RESULT_BAD_ADDRESS)
	{
		return 68;
	}
	sprintf((char*)&pcFirst[64], "read %s", (const char*)pcFirst);
	uiOther = 0;
	uiResult = KernalShareBanks((void*)pcSecond, 1, &uiOther);
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		return 80 + uiResult;
	}
	strcpy((char*)pcSecond, "MPU1's block");
	pcFirst[PRINT_OTHER_ID] = (char)uiOther;
	for (i = 0; (pcFirst[PRINT_GO] == 0) && (i < PRINT_POLLS); i++)
	{
		KernalSleep(1);
	}
	if (pcFirst[PRINT_GO] == 0)
	{
		return 90;
	}
	strcpy((char*)pcSecond, "MPU1's block, later");
	return 13;
}


//////////////////////////////////////////////////////////////////////////
//
// C11: shared memory across processors.  MPU0's program shares a block,
// runs print.exe 13 on MPU1 with it (PrintSharedChild), maps the block
// that shares and reads both, and after it ends reads its block again
// (still there: this program maps it).  Then both are unmapped, freed,
// and shared again with the same IDs.
//
//////////////////////////////////////////////////////////////////////////
static void PrintShared(void)
{
	volatile char*	pcFirst;
	volatile char*	pcSecond;
	uint16			uiProgram;
	uint16			uiExitCode;
	uint16			uiResult;
	uint8			uiShared;
	uint8			uiOther;
	int				i;

	pcFirst = (volatile char*)PRINT_FIRST_BANK;
	pcSecond = (volatile char*)PRINT_SECOND_BANK;
	uiShared = 0;
	uiResult = KernalShareBanks((void*)pcFirst, 1, &uiShared);
	printf("Shared %u as %u", (unsigned int)uiResult, (unsigned int)uiShared);
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		printf("\n");
		return;
	}
	strcpy((char*)pcFirst, "From MPU0");
	uiProgram = 0;
	uiResult = KernalStartProgram(PRINT_PATH, KernalNumberArguments((uint16)(13 | (uiShared << 8)), gszArguments), KERNAL_START_ON(1), &uiProgram);
	printf(", MPU1 start %u\n", (unsigned int)uiResult);
	if (uiResult == KERNAL_RESULT_SUCCESS)
	{
		for (i = 0; (pcFirst[PRINT_OTHER_ID] == 0) && (i < PRINT_POLLS); i++)
		{
			KernalSleep(1);
		}
		uiOther = (uint8)pcFirst[PRINT_OTHER_ID];
		uiResult = KernalMapShared(uiOther, (void*)pcSecond);
		printf("MPU1 wrote \"%s\", shared %u, mapped %u: \"%s\"\n", (const char*)&pcFirst[64], (unsigned int)uiOther, (unsigned int)uiResult,
			   (uiResult == KERNAL_RESULT_SUCCESS) ? (const char*)pcSecond : "");
		pcFirst[PRINT_GO] = 1;
		uiExitCode = 0;
		KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode);
		printf("MPU1 exit %u, then \"%s\"\n", (unsigned int)uiExitCode, (uiResult == KERNAL_RESULT_SUCCESS) ? (const char*)pcSecond : "");
		if (uiResult == KERNAL_RESULT_SUCCESS)
		{
			KernalUnmapShared((void*)pcSecond);
		}
	}
	KernalUnmapShared((void*)pcFirst);

	uiShared = 0;
	uiOther = 0;
	uiResult = KernalShareBanks((void*)pcFirst, 1, &uiShared);
	printf("Again %u:%u", (unsigned int)uiResult, (unsigned int)uiShared);
	uiResult = KernalShareBanks((void*)pcSecond, 1, &uiOther);
	printf(" %u:%u\n", (unsigned int)uiResult, (unsigned int)uiOther);
	KernalUnmapShared((void*)pcFirst);
	KernalUnmapShared((void*)pcSecond);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the console is this program's, as the program list says.
//
//////////////////////////////////////////////////////////////////////////
static bool PrintHasConsole(void)
{
	SKernalProgramInfo	sInfo;
	uint16				uiAfter;
	uint16				uiMe;

	uiMe = KernalProgramID();
	uiAfter = 0;
	while (KernalNextProgram(uiAfter, &sInfo) == KERNAL_RESULT_SUCCESS)
	{
		if (sInfo.uiProgram == uiMe)
		{
			return sInfo.bConsole != 0;
		}
		uiAfter = sInfo.uiProgram;
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// print.exe 14 on MPU1 (C12), the argument's high byte saying how it was
// started.  1: sharing the console: writes to it, adds a screen image and
// removes it, and adds another it leaves for its end to free (exit 14).
// 2: without: what it writes is dropped, and its wait on the console's
// input waits until PrintConsole gives it the console, then for the
// input, which doesn't come (exit 15).
//
//////////////////////////////////////////////////////////////////////////
static int PrintConsoleChild(uint8 uiMode)
{
	static uint8	auiPixels[PRINT_IMAGE_SIDE * PRINT_IMAGE_SIDE];
	void*			pvPixels;
	uint16			uiImage;
	uint16			uiResult;

	if (uiMode == 1)
	{
		uiImage = 0;
		uiResult = KernalScreenAddImage(auiPixels, PRINT_IMAGE_SIDE, PRINT_IMAGE_SIDE, 0, KERNAL_SCREEN_NO_PALETTE, &uiImage);
		printf("MPU1 shares the console, image %u", (unsigned int)uiResult);
		pvPixels = NULL;
		uiResult = KernalScreenRemoveImage(uiImage, &pvPixels);
		printf(", removed %u %s\n", (unsigned int)uiResult, (pvPixels == auiPixels) ? "here" : "elsewhere");
		fflush(stdout);
		KernalScreenAddImage(auiPixels, PRINT_IMAGE_SIDE, PRINT_IMAGE_SIDE, 0, KERNAL_SCREEN_NO_PALETTE, &uiImage);
		return 14;
	}
	printf("MPU1 in the background\n");
	fflush(stdout);
	uiResult = KernalDeviceWait(KERNAL_STANDARD_INPUT, KERNAL_CONSOLE_WAIT_INPUT, PRINT_CONSOLE_WAIT);
	printf("MPU1 has the console %u, wait %u\n", PrintHasConsole() ? 1u : 0u, (unsigned int)uiResult);
	fflush(stdout);
	return 15;
}


//////////////////////////////////////////////////////////////////////////
//
// C12: the console and the screen are MPU0's, for programs on any
// processor.  print.exe 14 on MPU1 started sharing the console
// (PrintConsoleChild), and then every image handle, which shows that its
// end freed the image it left.  Then print.exe 14 on MPU1 started
// without, given the console part way through its wait; this program's
// line after it shows that the console came back when it ended.
//
//////////////////////////////////////////////////////////////////////////
static void PrintConsole(void)
{
	static uint16	auiImages[KERNAL_SCREEN_MAX_IMAGES];
	static uint8	auiPixels[PRINT_IMAGE_SIDE * PRINT_IMAGE_SIDE];
	uint16			uiProgram;
	uint16			uiExitCode;
	uint16			uiResult;
	uint16			uiImages;
	void*			pvPixels;

	uiProgram = 0;
	uiExitCode = 0;
	uiResult = KernalStartProgram(PRINT_PATH, KernalNumberArguments((uint16)(14 | (1 << 8)), gszArguments), (uint16)(KERNAL_START_ON(1) | KERNAL_START_SHARE), &uiProgram);
	if (uiResult == KERNAL_RESULT_SUCCESS)
	{
		KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode);
	}
	for (uiImages = 0; uiImages < KERNAL_SCREEN_MAX_IMAGES; uiImages++)
	{
		if (KernalScreenAddImage(auiPixels, PRINT_IMAGE_SIDE, PRINT_IMAGE_SIDE, 0, KERNAL_SCREEN_NO_PALETTE, &auiImages[uiImages]) != KERNAL_DEVICE_SUCCESS)
		{
			break;
		}
	}
	printf("Sharing %u, exit %u, images %u\n", (unsigned int)uiResult, (unsigned int)uiExitCode, (unsigned int)uiImages);
	while (uiImages > 0)
	{
		uiImages--;
		KernalScreenRemoveImage(auiImages[uiImages], &pvPixels);
	}

	uiResult = KernalStartProgram(PRINT_PATH, KernalNumberArguments((uint16)(14 | (2 << 8)), gszArguments), KERNAL_START_ON(1), &uiProgram);
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		printf("Console start %u\n", (unsigned int)uiResult);
		return;
	}
	fflush(stdout);
	KernalSleep(PRINT_CONSOLE_GIVE);
	uiResult = KernalGiveConsole(uiProgram);
	uiExitCode = 0;
	KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode);
	printf("Gave %u, exit %u, console %u\n", (unsigned int)uiResult, (unsigned int)uiExitCode, PrintHasConsole() ? 1u : 0u);
}


//////////////////////////////////////////////////////////////////////////
//
// C10 and C15: PRINT_PLACED programs started without naming a processor,
// each going to the least busy (each sleeps, so counts 1, and this one
// runs, so counts 2), then every program on every processor listed, and
// the placed ones ended and waited for.
//
//////////////////////////////////////////////////////////////////////////
static void PrintPlaced(void)
{
	SKernalProgramInfo	sInfo;
	uint16				auiPrograms[PRINT_PLACED];
	uint16				uiExitCode;
	uint16				uiAfter;
	uint16				uiResult;
	int					i;

	printf("Placed on");
	for (i = 0; i < PRINT_PLACED; i++)
	{
		auiPrograms[i] = 0;
		uiResult = KernalStartProgram(PRINT_PATH, KernalNumberArguments(11, gszArguments), 0, &auiPrograms[i]);
		if (uiResult == KERNAL_RESULT_SUCCESS)
		{
			printf(" %u", (unsigned int)(auiPrograms[i] >> KERNAL_PROGRAM_PROCESSOR_SHIFT));
		}
		else
		{
			printf(" fail %u", (unsigned int)uiResult);
		}
		KernalSleep(PRINT_PLACED_SETTLE);
	}
	printf("\n");

	uiAfter = 0;
	while (KernalNextProgram(uiAfter, &sInfo) == KERNAL_RESULT_SUCCESS)
	{
		printf("Program %u:%u %s\n", (unsigned int)(sInfo.uiProgram >> KERNAL_PROGRAM_PROCESSOR_SHIFT), (unsigned int)(sInfo.uiProgram & 0xFF), sInfo.szPath);
		uiAfter = sInfo.uiProgram;
	}

	printf("Ended");
	for (i = 0; i < PRINT_PLACED; i++)
	{
		uiExitCode = 0;
		uiResult = KernalEndProgram(auiPrograms[i]);
		if (uiResult == KERNAL_RESULT_SUCCESS)
		{
			uiResult = KernalWaitForProgram(auiPrograms[i], KERNAL_WAIT_FOREVER, &uiExitCode);
		}
		printf(" %u:%u", (unsigned int)uiResult, (unsigned int)uiExitCode);
	}
	printf("\n");
}


//Argument 15: its command line, as main was given it.
static int PrintArguments(int argc, char** argv)
{
	int		i;

	printf("%d", argc);
	for (i = 0; i < argc; i++)
	{
		printf(" [%s]", argv[i]);
	}
	printf("\n");
	return 15;
}


//Argument 16: whether time(), in local time, is the minute argv[2] and argv[3] give, or the next.
static int PrintTimeAgrees(int argc, char** argv)
{
	struct tm	sGiven;
	struct tm*	psNow;
	time_t		tNow;
	time_t		tGiven;

	tNow = time(NULL);
	psNow = localtime(&tNow);
	printf("%04d-%02d-%02d %02d:%02d\n", psNow->tm_year + 1900, psNow->tm_mon + 1, psNow->tm_mday, psNow->tm_hour, psNow->tm_min);
	memset(&sGiven, 0, sizeof(struct tm));
	if ((argc != 4) || (sscanf(argv[2], "%d-%d-%d", &sGiven.tm_year, &sGiven.tm_mon, &sGiven.tm_mday) != 3) ||
		(sscanf(argv[3], "%d:%d", &sGiven.tm_hour, &sGiven.tm_min) != 2))
	{
		return 70;
	}
	sGiven.tm_year -= 1900;
	sGiven.tm_mon--;
	tGiven = mktime(&sGiven);
	return ((tNow >= tGiven) && (tNow < tGiven + 120)) ? 16 : 70;
}


//Argument 18: the files argv[2] and argv[3] open for writing until it is ended.
static int PrintHoldFiles(int argc, char** argv)
{
	FILE*	pfFirst;
	FILE*	pfSecond;

	if (argc != 4)
	{
		return 80;
	}
	pfSecond = fopen(argv[3], "w");
	pfFirst = fopen(argv[2], "w");
	if (!pfFirst || !pfSecond || (fputs("Held\n", pfFirst) < 0) || (fflush(pfFirst) != 0))
	{
		return 81;
	}
	KernalSleep(PRINT_HELD_SLEEP);
	return ((fclose(pfFirst) == 0) && (fclose(pfSecond) == 0)) ? 18 : 82;
}


int main(int argc, char** argv)
{
	int		i;

	guiArgument = KernalArgumentNumber(argc, argv);
	if (guiArgument == 15)
	{
		return PrintArguments(argc, argv);
	}
	if (guiArgument == 16)
	{
		return PrintTimeAgrees(argc, argv);
	}
	if (guiArgument == 17)
	{
		printf("Clock rate %lu\n", (unsigned long)KernalGetClockRate());
		return 17;
	}
	if (guiArgument == 18)
	{
		return PrintHoldFiles(argc, argv);
	}
	if (guiArgument == 1)
	{
		printf("Failing a check\n");
		fputs("Not flushed yet", stdout);
		__Break();
		return 0;
	}
	if (guiArgument == 3)
	{
		printf(PrintProductsRight() ? "Products right\n" : "Products wrong\n");
		return 3;
	}
	if (guiArgument == 4)
	{
		gbQuickExit = true;
		atexit(PrintAtExit);
		at_quick_exit(PrintAtQuickExitFirst);
		at_quick_exit(PrintAtQuickExitSecond);
		printf("Before quick_exit\n");
		quick_exit(4);
	}
	if (guiArgument == 5)
	{
		return (PrintProfileWork() != 0) ? 5 : 6;
	}
	if ((guiArgument & 0xFF) == 14)
	{
		return PrintConsoleChild((uint8)(guiArgument >> 8));
	}
	if ((guiArgument & 0xFF) == 13)
	{
		return PrintSharedChild((uint8)(guiArgument >> 8));
	}
	if (guiArgument == 11)
	{
		return (KernalSleep(PRINT_PLACED_SLEEP) == KERNAL_RESULT_ENDED) ? 11 : 12;
	}
	if ((guiArgument & 0xFF) == 8)
	{
		return PrintOnBoards((guiArgument >> 8) & 0x7F, (guiArgument & 0x8000) != 0);
	}
	if ((guiArgument == 6) || (guiArgument == 7))
	{
		SKernalDeviceInfo	sInfo;
		uint16				uiIndex;

		for (uiIndex = 0; KernalDeviceInfo(uiIndex, &sInfo) == KERNAL_DEVICE_SUCCESS; uiIndex++)
		{
			printf("Board %u:%u %s, %u units, %s\n", (unsigned int)(sInfo.uiSlot >> KERNAL_DEVICE_PROCESSOR_SHIFT), (unsigned int)(sInfo.uiSlot & KERNAL_DEVICE_SOCKET_MASK),
				   sInfo.szName, (unsigned int)sInfo.uiNumUnits, sInfo.szDriverFile[0] ? sInfo.szDriverFile : "-");
		}
		if (guiArgument == 7)
		{
			PrintOnSatellites();
			PrintToMPU1();
			PrintPlaced();
			PrintShared();
			PrintConsole();
		}
		return 0;
	}
	if (guiArgument == 2)
	{
		__BreakGoesOnUnwatched(true);
		printf("Failing a check\n");
		__Break();
		printf("Went on\n");
		return 2;
	}

	printf("Total Failed: %d\n", 0);
	for (i = 1; i <= 3; i++)
	{
		printf("Line %d of %d\n", i, 3);
	}
	puts("puts");
	fputs("stderr\n", stderr);
	for (i = 0; i < 150; i++)
	{
		putchar('a' + (i % 26));
	}
	putchar('\n');
	fputs("No newline at the end", stdout);
	return 0;
}

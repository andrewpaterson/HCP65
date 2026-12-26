#ifndef __HCP65_USER_H__
#define __HCP65_USER_H__
#include <time.h>
#include "BaseLib/PrimitiveTypes.h"


//Kernal calls for a program the HCP65 kernal runs (UserCalls.asm).  A program exits by returning from main (or by
//calling exit).  Paths are FAT paths on the SD card ("\\OS\\INIT.EXE").

#define KERNAL_RESULT_SUCCESS		0
#define KERNAL_RESULT_NOT_FOUND		1		//No such file.
#define KERNAL_RESULT_BAD_FILE		2		//Not an executable, or a file that couldn't be read.
#define KERNAL_RESULT_NO_MEMORY		3
#define KERNAL_RESULT_NO_ENTRY		4		//An executable without UserStart.
#define KERNAL_RESULT_EXITED		5		//KernalExecute: the program ran and exited.
#define KERNAL_RESULT_NO_PROCESS	6		//KernalExecute and KernalStartProgram: 13 programs are running.
#define KERNAL_RESULT_BAD_ADDRESS	7		//An executable with code or data where its stack or heap is (below bank 1, or
										//from $200000).  Or memory a call was given that the program hasn't.
#define KERNAL_RESULT_END			8		//KernalDirectoryEntry: there are no more entries.
#define KERNAL_RESULT_STACK_OVERFLOW	9	//KernalExecute: the program's stack grew past its room (over the canary at
										//$000200 of its bank 0), found at its next kernal call, which ended it.
#define KERNAL_RESULT_NULL_WRITE	10		//KernalExecute: the program wrote through a NULL pointer (over the canary at
										//$000000), found at its next kernal call, which ended it.
#define KERNAL_RESULT_NO_HANDLE		11		//KernalFileOpen: KERNAL_MAX_OPEN_FILES files are open.
#define KERNAL_RESULT_BAD_HANDLE	12		//A file call given a handle that isn't the program's.
#define KERNAL_RESULT_NOT_EMPTY		13		//KernalRemoveDirectory: the directory has files or directories in it.
#define KERNAL_RESULT_ENDED			14		//KernalWaitForProgram and KernalSleep: the caller was asked to end.
#define KERNAL_RESULT_RUNNING		15		//KernalWaitForProgram: the program hasn't ended yet.
#define KERNAL_RESULT_NOT_CHILD		16		//KernalWaitForProgram: it isn't the caller's child.
#define KERNAL_RESULT_NOT_FOREGROUND	17	//KernalGiveConsole: the caller hasn't the console.
#define KERNAL_RESULT_NO_PROCESSOR	18		//KernalStartProgram: the processor it names isn't up, or didn't answer.
#define KERNAL_RESULT_NO_CLOCK		19		//KernalGetTime and KernalSetTime: the machine has no clock, or it isn't set.
#define KERNAL_RESULT_BAD_TIME		20		//KernalSetTime and KernalSetZone: a time or zone the clock doesn't keep.
#define KERNAL_RESULT_IN_USE		21		//KernalUnmount and KernalFormat: a file on the card is open.  A file's calls, and running
											//one: it is open for writing, or would be changed while it is open.
#define KERNAL_RESULT_BAD_ARGUMENTS	22		//KernalExecute and KernalStartProgram: the arguments are KERNAL_COMMAND_LINE_SIZE
											//or longer, or not in the caller's memory.
#define KERNAL_RESULT_BAD_ACCESS	23		//KernalExecute: the program read or wrote a bank it hasn't, which ended it.  Only
											//on a machine with the Bad Access board: without it nothing notices.

#define KERNAL_ENDED_EXIT_CODE		0xFFFE	//The exit code of a program that was ended (KernalEndProgram).

#define KERNAL_FILE_NOT_FOUND		0xFFFFFFFF

//Garth Wilson's maths tables, in main memory where every process has them (UserMathTables.asm).  The kernal loads them
//from the SD card the first time a program asks (KernalLoadMathTables): every program linked with UserMathTables.asm,
//at its start (UserStart), and INIT.  All of MULT, and the upper half of INVERT (the reciprocals of $8000 to $FFFF,
//the soft float's); the file has all of it.
//The addresses are a process's, the top of its banks below its own bank $FF; physically the tables are main memory's
//first four free banks ($400000 to $43FFFF with one Memory Board), which the kernal maps there in every process.
#define KERNAL_MATH_MULT_PATH		"\\OS\\Math\\MULT.BIN"
#define KERNAL_MATH_MULT_ADDRESS	0xFB0000
#define KERNAL_MATH_MULT_SIZE		0x20000
#define KERNAL_MATH_INVERT_PATH		"\\OS\\Math\\INVERT.BIN"
#define KERNAL_MATH_INVERT_OFFSET	0x20000		//Where the upper half starts in the file.
#define KERNAL_MATH_INVERT_ADDRESS	0xFD0000
#define KERNAL_MATH_INVERT_SIZE		0x20000


#define KERNAL_PROGRAM_PATH_LENGTH	128		//The longest path a program is run from, with its end.

//Gives the kernal a value it keeps in its status (for tests).
extern "C" void		KernalPutValue(uint16 uiValue) noexcept;

//Runs the executable szPath as a new program, the caller's child, and waits for it to exit.  It gets szArguments (its
//command line after its path: see SKernalCommandLine), and the console while it runs if the caller has it.  Returns
//KERNAL_RESULT_EXITED with its exit code in *puiExitCode (KERNAL_ENDED_EXIT_CODE if it was ended), or why it couldn't
//run (KERNAL_RESULT_BAD_ARGUMENTS for arguments KERNAL_COMMAND_LINE_SIZE or longer).
extern "C" uint16	KernalExecute(const char* szPath, const char* szArguments, uint16* puiExitCode) noexcept;

//A program's command line: the kernal writes its path and its arguments, as its parent gave them, at
//KERNAL_COMMAND_LINE_ADDRESS in its bank $FF as it loads it (the start up program's arguments are what follows its path
//on \OS\STARTUP.TXT's first line, the shell's what follows the program's name).  UserStart.asm has Libc65 split them into
//words before main(int argc, char** argv): argv[0] is the path, the words follow, split at spaces and tabs, double quotes
//keeping spaces in a word and taken off ("\OS\My File.DRG" is one).
#define KERNAL_COMMAND_LINE_ADDRESS	0xFF0400
#define KERNAL_COMMAND_LINE_SIZE	128		//The longest arguments, with their end.

struct SKernalCommandLine
{
	char	szPath[KERNAL_PROGRAM_PATH_LENGTH];		//+0
	char	szArguments[KERNAL_COMMAND_LINE_SIZE];	//+128
};

//For a program that takes a number (a program's argument was one 16 bit number before the command line): uiNumber
//in decimal into szDest, KERNAL_NUMBER_ARGUMENTS long, as the arguments of a program it runs,
#define KERNAL_NUMBER_ARGUMENTS		6

static inline const char* KernalNumberArguments(uint16 uiNumber, char* szDest)
{
	char	szDigits[KERNAL_NUMBER_ARGUMENTS];
	uint16	uiDigits;
	uint16	i;

	uiDigits = 0;
	do
	{
		szDigits[uiDigits] = (char)('0' + (uiNumber % 10));
		uiNumber = (uint16)(uiNumber / 10);
		uiDigits++;
	}
	while (uiNumber != 0);
	for (i = 0; i < uiDigits; i++)
	{
		szDest[i] = szDigits[uiDigits - 1 - i];
	}
	szDest[uiDigits] = '\0';
	return szDest;
}

//and its first argument read back: argv[1] as a number, decimal or hexadecimal after "0x", 0 without one or if it
//isn't one.
static inline uint16 KernalArgumentNumber(int argc, char** argv)
{
	const char*	sz;
	uint16		uiNumber;
	uint16		uiBase;
	uint16		uiDigit;

	if ((argc < 2) || (argv[1] == NULL))
	{
		return 0;
	}
	sz = argv[1];
	uiBase = 10;
	if ((sz[0] == '0') && ((sz[1] == 'x') || (sz[1] == 'X')))
	{
		uiBase = 16;
		sz += 2;
	}
	uiNumber = 0;
	for (; *sz != '\0'; sz++)
	{
		if ((*sz >= '0') && (*sz <= '9'))
		{
			uiDigit = (uint16)(*sz - '0');
		}
		else if ((uiBase == 16) && (*sz >= 'a') && (*sz <= 'f'))
		{
			uiDigit = (uint16)(*sz - 'a' + 10);
		}
		else if ((uiBase == 16) && (*sz >= 'A') && (*sz <= 'F'))
		{
			uiDigit = (uint16)(*sz - 'A' + 10);
		}
		else
		{
			return 0;
		}
		if (uiDigit >= uiBase)
		{
			return 0;
		}
		uiNumber = (uint16)(uiNumber * uiBase + uiDigit);
	}
	return uiNumber;
}

//Programs running together (UserPrograms.cpp, COP 18).  Up to 13 programs run at once, each in turns of
//KERNAL_PROGRAM_TURN_TICKS while it doesn't sleep in a kernal call.  KernalExecute runs one and waits for it, giving it
//the console while it runs if the caller had it.  KernalStartProgram starts one and goes on: it runs in the
//background, where it reads nothing from the console, its writes are dropped unless it was started with
//KERNAL_START_SHARE, and KernalDeviceWait on KERNAL_STANDARD_INPUT sleeps until it is given the console
//(KernalGiveConsole).  A program that ends before its children leaves them running, the kernal's: they are
//forgotten as they end.  When the start up program ends, every program does.
#define KERNAL_PROGRAM_TURN_TICKS	5		//A turn, in the timer's ticks (KernalTicks: 256 a second).
#define KERNAL_WAIT_FOREVER			0xFFFFFFFF

#define KERNAL_START_SHARE			0x02	//KernalStartProgram: its console writes are shown in the background too.
#define KERNAL_START_PROCESSOR_SHIFT	8	//KernalStartProgram: the processor to run it on (KERNAL_START_ON), the least busy if 0.
#define KERNAL_START_ON(n)			((uint16)((n) + 1) << KERNAL_START_PROCESSOR_SHIFT)
#define KERNAL_PROGRAM_PROCESSOR_SHIFT	8	//A program's ID: its processor's number above, its ID on that processor below.
#define KERNAL_MAX_PROGRAM_PROCESSORS	3	//MPU0 to MPU2.

#define KERNAL_PROGRAM_RUNNABLE		1		//SKernalProgramInfo's uiState.
#define KERNAL_PROGRAM_SLEEPING		2		//In a kernal call that waits.
#define KERNAL_PROGRAM_ENDED		3		//It has ended and its parent hasn't waited for it yet.

struct SKernalProgramInfo
{
	uint16	uiProgram;		//Its ID, with its processor's number above KERNAL_PROGRAM_PROCESSOR_SHIFT.
	uint8	uiParent;		//The program on its processor that started it (0: the kernal, or another processor).
	uint8	uiState;		//KERNAL_PROGRAM_*.
	uint8	bConsole;		//It has the console.
	char	szPath[KERNAL_PROGRAM_PATH_LENGTH];
};

//Starts the executable szPath as a new program, the caller's child, in the background with szArguments
//(SKernalCommandLine) and uiFlags (KERNAL_START_*); its ID goes in *puiProgram.  KERNAL_RESULT_SUCCESS or why it
//couldn't start (KERNAL_RESULT_NO_PROCESS: 13 are running).  On Mainboard Full a program on MPU0 starts one on the
//least busy processor (2 for each program that runs, 1 for each that sleeps; MPU0 if they are as busy: the kernal's
//design page, Kernal/Docs/hcp65/design/kernal.md, On Mainboard Full), or on the one KERNAL_START_ON names, and it
//stays there; a program on MPU1 or MPU2 starts one on its own processor.  One on MPU1 or MPU2 reads files through
//MPU0; KERNAL_RESULT_NO_PROCESSOR if that processor isn't up.  Every program's ID has its processor's number above
//KERNAL_PROGRAM_PROCESSOR_SHIFT: KernalWaitForProgram, KernalEndProgram, KernalNextProgram and KernalGiveConsole take
//any.  The console and the screen are MPU0's: a program on MPU1 or MPU2 uses them as one on MPU0 does, its calls
//carried there.
extern "C" uint16	KernalStartProgram(const char* szPath, const char* szArguments, uint16 uiFlags, uint16* puiProgram);

//Waits up to uiTicks (or KERNAL_WAIT_FOREVER) for the caller's child uiProgram to end, then forgets it.  Returns
//KERNAL_RESULT_EXITED with its exit code in *puiExitCode (KERNAL_ENDED_EXIT_CODE if it was ended), or
//KERNAL_RESULT_STACK_OVERFLOW, KERNAL_RESULT_NULL_WRITE or KERNAL_RESULT_BAD_ACCESS as KernalExecute does;
//KERNAL_RESULT_RUNNING if it hasn't ended yet, KERNAL_RESULT_NOT_CHILD if it isn't the caller's child (or was already
//waited for), and KERNAL_RESULT_ENDED if the caller is asked to end while it waits.
extern "C" uint16	KernalWaitForProgram(uint16 uiProgram, uint32 uiTicks, uint16* puiExitCode);

//Asks uiProgram to end: it ends at its next kernal call or turn, its exit code KERNAL_ENDED_EXIT_CODE; a kernal call
//it is waiting in gives up.  KERNAL_RESULT_NOT_FOUND if there is no such program running.
extern "C" uint16	KernalEndProgram(uint16 uiProgram);

//The running program after uiAfter (0 for the first), highest ID first, into *psInfo.  KERNAL_RESULT_END after the
//last.
extern "C" uint16	KernalNextProgram(uint16 uiAfter, SKernalProgramInfo* psInfo);

//Sleeps for uiTicks of the timer while other programs run.  KERNAL_RESULT_ENDED if the program was asked to end first.
extern "C" uint16	KernalSleep(uint32 uiTicks);

//Gives the console to uiProgram, on any processor; it goes back to the caller when uiProgram ends.
//KERNAL_RESULT_NOT_FOREGROUND if the caller hasn't got it, KERNAL_RESULT_NOT_FOUND if there is no such program running.
extern "C" uint16	KernalGiveConsole(uint16 uiProgram);

//The program's own ID.
extern "C" uint16	KernalProgramID(void);

//The time from the mainboard's real time clock, in UTC seconds since 1970 (Kernal/KernalClock.h).  KernalGetTime gives
//1980-01-01 00:00:00 and KERNAL_RESULT_NO_CLOCK when the machine has no clock or it isn't set (or holds no date).
//KernalSetTime sets it (KERNAL_RESULT_BAD_TIME outside 2000 to 2199; KERNAL_RESULT_NO_CLOCK with no clock).  Libc65's
//time() is KernalGetTime's time.  The zone is the minutes local time is ahead of UTC (-720 to 840), which Libc65's
//localtime adds and mktime takes away: the kernal keeps it until the machine is reset, 0 at start up, and the Shell
//keeps it in \OS\CLOCK.TXT.  Programs on any processor reach MPU0's clock.
//
//The kernal moves only the clock's registers: the program call's uiAddress is KERNAL_CLOCK_NUM_REGISTERS bytes, BCD as
//the BQ4802 holds them, and Libc65 (time.cpp) does the sums.  Their order (KernalGetTime's): the seconds, the minutes,
//the hours (24 hour), the day, the day of the week (1 to 7, Sunday 1), the month, the year and the century.
#define KERNAL_ZONE_MIN				-720
#define KERNAL_ZONE_MAX				840
#define KERNAL_CLOCK_NUM_REGISTERS	8
extern "C" uint16	KernalGetTime(time_t* ptTime);
extern "C" uint16	KernalSetTime(time_t tTime);
extern "C" uint16	KernalGetZone(int16* piMinutes);
extern "C" uint16	KernalSetZone(int16 iMinutes);

//The timer's ticks since the program's processor started, KERNAL_TICKS_PER_SECOND a second (they wrap after 194
//days): what KernalSleep and the waits count.  Libc65's clock() is these in milliseconds, and BaseLib's
//GetDebugTickCount and GetDebugMicroseconds are made from them (Libc65's time.h has them as __TimeKernalTicks and
//__TIME_KERNAL_TICKS_PER_SECOND, as it doesn't include HCP65/User).
#define KERNAL_TICKS_PER_SECOND		256
extern "C" uint32	KernalGetTicks(void);

//The program's processor's clock in Hz, which the kernal measures against the timer as it starts, to the nearest kHz:
//its cycles a second.  A VIA's PHI2 is half of it (HCP65VIABoard.h).
extern "C" uint32	KernalGetClockRate(void);

//How the program calls reach the kernal: one block, which the kernal reads and writes in the program's memory.
#define KERNAL_PROGRAM_CALL_START		0
#define KERNAL_PROGRAM_CALL_WAIT		1
#define KERNAL_PROGRAM_CALL_END			2
#define KERNAL_PROGRAM_CALL_NEXT		3
#define KERNAL_PROGRAM_CALL_SLEEP		4
#define KERNAL_PROGRAM_CALL_GIVE_CONSOLE	5
#define KERNAL_PROGRAM_CALL_ID			6
#define KERNAL_PROGRAM_CALL_GET_TIME	7
#define KERNAL_PROGRAM_CALL_SET_TIME	8
#define KERNAL_PROGRAM_CALL_GET_ZONE	9
#define KERNAL_PROGRAM_CALL_SET_ZONE	10
#define KERNAL_PROGRAM_CALL_TICKS		11
#define KERNAL_PROGRAM_CALL_CLOCK_RATE	12

struct SKernalProgramCall
{
	uint16	uiCall;			//+0   KERNAL_PROGRAM_CALL_*.
	uint16	uiProgram;		//+2   Wait, end, next (after) and give console: the program.
	uint32	uiPath;			//+4   Start: the path (in the program's memory).
	uint32	uiValue;		//+8   Start: the flags (high word).  Wait and sleep: the ticks.  Set zone: the zone.
	uint32	uiAddress;		//+12  Start: the arguments.  Next: where the SKernalProgramInfo goes.  Get and set time: the clock's registers.
	uint32	uiResult;		//+16  Start: the ID.  Wait: the exit code.  ID: the ID.  Get zone: the zone.  Ticks: the ticks.  Clock rate: Hz.
};

extern "C" uint16	KernalProgramCall(SKernalProgramCall* psCall) noexcept;


//Threads (UserThreads.cpp, COP 19; Kernal/Docs/hcp65/design/kernal.md, Threads).  A program's threads share all of its memory, bank 0 too,
//so a pointer to one's local works in another.  Each thread's stack is a part of the program's bank 0: main's from
//$EFFF down, the threads' from $0200 up, each with a canary at its bottom that the kernal checks at the thread's kernal
//calls (a stack grown past it ends the program, KERNAL_RESULT_STACK_OVERFLOW).  A thread takes one of the 13 places
//programs have, and its stack room has its copy of the program's thread_local data (each thread's own: the compiler's
//CCPPTargetW65C816::HasThreadBlocks), cleared, then made as main's was (the tinit table, UserThreadBegin), and
//destroyed from the thread's exit list as it ends.  It runs fEntry(pvArgument) from UserThreadStart (UserCalls.asm);
//returning from fEntry, or KernalEndThread, ends the thread, its result kept until KernalWaitForThread takes it, unless
//it was let go (KernalLetGoThread): then it is forgotten as it ends.  Returning from main, exit() and KernalEndProgram
//end every thread of the program; the program's handles, files and memory are freed when its last thread has gone.
//Thread IDs are a program's.
#define KERNAL_THREAD_STACK_SIZE	0x4000		//The stack a thread gets if it asks for 0; others are rounded up to 256 bytes.

typedef void* (*KernalThreadEntry)(void* pvArgument);

//Starts a thread running fEntry(pvArgument) on a stack of uiStackSize bytes; its ID goes in *puiThread.
//KERNAL_RESULT_SUCCESS, KERNAL_RESULT_NO_PROCESS (13 programs and threads are running), KERNAL_RESULT_NO_MEMORY (no
//room for its stack in bank 0 that leaves main's 1KB below where it is now) or KERNAL_RESULT_ENDED (the program is
//being ended).
extern "C" uint16	KernalStartThread(KernalThreadEntry fEntry, void* pvArgument, uint16 uiStackSize, uint16* puiThread);

//Waits up to uiTicks (or KERNAL_WAIT_FOREVER) for the program's thread uiThread to end, then forgets it: its result in
//*ppvResult.  KERNAL_RESULT_SUCCESS, KERNAL_RESULT_RUNNING if it hasn't ended yet, KERNAL_RESULT_NOT_CHILD if it
//isn't another of the program's threads (or was let go, or waited for already), KERNAL_RESULT_ENDED if the caller is
//asked to end while it waits.
extern "C" uint16	KernalWaitForThread(uint16 uiThread, uint32 uiTicks, void** ppvResult);

//Lets the program's thread uiThread go: nothing waits for it, and it is forgotten as it ends.  KERNAL_RESULT_NOT_CHILD
//as KernalWaitForThread.
extern "C" uint16	KernalLetGoThread(uint16 uiThread);

//Ends the calling thread with pvResult.  It returns only in main, which isn't a thread: KERNAL_RESULT_NOT_FOUND.
extern "C" uint16	KernalEndThread(void* pvResult);

//Gives the rest of the caller's turn to the next program or thread that can run (COP 20, UserCalls.asm).
extern "C" void		KernalYield(void) noexcept;

//The calling thread's ID (main's is the program's own ID).
extern "C" uint16	KernalThreadID(void);

//Waiting on a word (a futex), for locks between a program's threads: a lock is a word taken
//with an atomic exchange (Libc65's <atomic>), and only a thread that finds it taken calls the kernal (about 3,100
//cycles).  KernalWaitOnAddress sleeps until another of the program's threads calls KernalWakeAddress on puiWord, for
//up to uiTicks (or KERNAL_WAIT_FOREVER), but only if *puiWord holds uiValue: the kernal reads it, and nothing runs
//between its look and the sleep, so no wake is lost.  KERNAL_RESULT_SUCCESS if it was woken or the word didn't hold
//uiValue, KERNAL_RESULT_RUNNING if the time ran out, KERNAL_RESULT_ENDED if the program is being ended,
//KERNAL_RESULT_BAD_ADDRESS if the word isn't the program's.  The word may be in a low bank (the heap may be there),
//which costs more.  KernalWakeAddress wakes up to uiCount of them, and returns how many it woke.  (COP 21 and 22.)
//
//Code that has I set (sei) isn't switched away from by the timer's turns, for up to a whole turn more
//(KERNAL_PROGRAM_TURN_TICKS), so it is atomic against the program's other threads, as Libc65's <atomic> is: hold it
//only for a few instructions (it holds off the machine's interrupts too).
extern "C" uint16	KernalWaitOnAddress(volatile uint16* puiWord, uint16 uiValue, uint32 uiTicks) noexcept;
extern "C" uint16	KernalWakeAddress(volatile uint16* puiWord, uint16 uiCount) noexcept;

//How the thread calls reach the kernal: one block, which the kernal reads and writes in the program's memory.
#define KERNAL_THREAD_CALL_START	0
#define KERNAL_THREAD_CALL_END		1
#define KERNAL_THREAD_CALL_WAIT		2
#define KERNAL_THREAD_CALL_LET_GO	3
#define KERNAL_THREAD_CALL_ID		4

struct SKernalThreadCall
{
	uint16	uiCall;			//+0   KERNAL_THREAD_CALL_*.
	uint16	uiThread;		//+2   Wait and let go: the thread.
	uint32	uiStart;		//+4   Start: UserThreadStart, which calls the entry.
	uint32	uiEntry;		//+8   Start: the entry.
	uint32	uiArgument;		//+12  Start: the entry's argument.  End: the result.
	uint32	uiValue;		//+16  Start: the stack's size.  Wait: the ticks.
	uint32	uiResult;		//+20  Start: the ID.  Wait: the result.  ID: the ID.
	uint32	uiBlockStart;	//+24  Start: the linked thread_local data (__tdata_start), of which the thread has a copy,
	uint32	uiBlockSize;	//+28  this many bytes (__tdata_end - __tdata_start).
};

extern "C" uint16	KernalThreadCall(SKernalThreadCall* psCall) noexcept;
extern "C" void		UserThreadStart(void) noexcept;
extern "C" void		UserThreadBegin(void);		//UserThreadStart's: makes the thread's thread_local objects (tinit).

//The size of the file szPath, or KERNAL_FILE_NOT_FOUND.
extern "C" uint32	KernalFileSize(const char* szPath) noexcept;

//Reads up to uiMaxSize bytes of the file szPath to pvDest.  KERNAL_RESULT_SUCCESS if it read the whole file.
extern "C" uint16	KernalFileLoad(const char* szPath, void* pvDest, uint32 uiMaxSize) noexcept;

//Reads the uiSize bytes of the file szPath from uiOffset to pvDest.  KERNAL_RESULT_SUCCESS, KERNAL_RESULT_NOT_FOUND,
//or KERNAL_RESULT_BAD_FILE if the file doesn't have them all.
extern "C" uint16	KernalFileRead(const char* szPath, uint32 uiOffset, void* pvDest, uint32 uiSize) noexcept;

//Directories and files beyond reading them (UserFiles.cpp, COP 13): an entry of a directory, a file written whole
//(made, or emptied first), a file deleted, a directory made.  Each returns KERNAL_RESULT_SUCCESS, or
//KERNAL_RESULT_NOT_FOUND (KernalDirectoryEntry: it isn't a directory) or KERNAL_RESULT_BAD_FILE.
//
//Every SD card is a directory: the card the machine started from is the root, \, and the card in socket n of the
//first SD Card Board is \SDn (of a later board b, \SDb.n), which the root lists after its own entries.  A card is
//mounted the first time a path reaches it, and stays so until KernalUnmount.
#define KERNAL_FILE_NAME_LENGTH		256		//FAT's longest name (255) and its end.
#define KERNAL_FILE_READ_ONLY		0x01		//SKernalDirectoryEntry's attributes (FAT's).
#define KERNAL_FILE_HIDDEN			0x02
#define KERNAL_FILE_SYSTEM			0x04
#define KERNAL_FILE_DIRECTORY		0x10
#define KERNAL_FILE_ARCHIVE			0x20

//An entry's dates and times are FAT's, as the card holds them, in the local time of the machine that wrote them:
//KERNAL_FILE_YEAR and the rest take them apart.  1980-01-01 00:00 is a file written with no clock set.
struct SKernalDirectoryEntry
{
	char	szName[KERNAL_FILE_NAME_LENGTH];
	uint32	uiSize;
	uint8	uiAttributes;		//KERNAL_FILE_*.
	uint16	uiCreateDate;
	uint16	uiCreateTime;
	uint16	uiModifyDate;		//When it was last written.
	uint16	uiModifyTime;
};

#define KERNAL_FILE_YEAR(uiDate)		(((uiDate) >> 9) + 1980)
#define KERNAL_FILE_MONTH(uiDate)		(((uiDate) >> 5) & 0xF)		//1 to 12.
#define KERNAL_FILE_DAY(uiDate)			((uiDate) & 0x1F)			//1 to 31.
#define KERNAL_FILE_HOUR(uiTime)		((uiTime) >> 11)
#define KERNAL_FILE_MINUTE(uiTime)		(((uiTime) >> 5) & 0x3F)
#define KERNAL_FILE_SECOND(uiTime)		(((uiTime) & 0x1F) * 2)		//Even: FAT keeps two second steps.

//The uiIndex'th entry (from 0, without "." and "..") of the directory szPath.  KERNAL_RESULT_END after the last.
extern "C" uint16	KernalDirectoryEntry(const char* szPath, uint16 uiIndex, SKernalDirectoryEntry* psEntry);
extern "C" uint16	KernalFileWrite(const char* szPath, const void* pvSource, uint32 uiSize);
extern "C" uint16	KernalFileDelete(const char* szPath);
extern "C" uint16	KernalMakeDirectory(const char* szPath);

//Lets the card szPath names (\SDn or \SDb.n) go, so it can be taken out: what the kernal has of it is written first.
//KERNAL_RESULT_IN_USE while a file on it is open; KERNAL_RESULT_NOT_FOUND if it isn't a card's name;
//KERNAL_RESULT_BAD_FILE if what the kernal had couldn't be written (the card is let go all the same).  A path that
//reaches the card mounts it again.
extern "C" uint16	KernalUnmount(const char* szPath);

//A volume: the card's name (SD1, SD1.1; "" for the system card), its FAT label, its clusters' size, how many it has
//and how many are free.  The free clusters are the FAT's, counted the first time after the card is mounted.
#define KERNAL_VOLUME_NAME_LENGTH	8		//SDb.n and its end.
#define KERNAL_VOLUME_LABEL_LENGTH	12		//FAT's 11 characters and the end.
#define KERNAL_VOLUME_FAT16			16		//SKernalVolumeInfo's uiFileSystem.
#define KERNAL_VOLUME_FAT32			32
struct SKernalVolumeInfo
{
	char	szName[KERNAL_VOLUME_NAME_LENGTH];
	char	szLabel[KERNAL_VOLUME_LABEL_LENGTH];
	uint32	uiClusterSize;		//Bytes.
	uint32	uiClusters;
	uint32	uiFreeClusters;
	uint16	uiFileSystem;		//KERNAL_VOLUME_FAT16 or KERNAL_VOLUME_FAT32.
};

//The volume szPath is on, or with szPath NULL the uiIndex'th volume: the system card's first, then each card's
//(mounting the cards that came up, which listing the root doesn't).  KERNAL_RESULT_NOT_FOUND if szPath names a card
//that isn't there, KERNAL_RESULT_END after the last volume, KERNAL_RESULT_BAD_FILE if the FAT couldn't be read,
//KERNAL_RESULT_BAD_ADDRESS if psInfo isn't the program's memory.
extern "C" uint16	KernalVolumeInfo(const char* szPath, uint16 uiIndex, SKernalVolumeInfo* psInfo);

//Formats the card szPath names (\SDn or \SDb.n), FAT32 (FAT16 if it is under 32.5MB), labelled szLabel (up to 11
//characters a short name can have, but no full stop, kept in capitals; NULL or "" for none), and mounts it: everything
//on it is gone.  KERNAL_RESULT_NOT_FOUND if it isn't a card's name (the system card has none) or no card is in the
//socket, KERNAL_RESULT_IN_USE while a file on it is open, KERNAL_RESULT_BAD_FILE for a label FAT can't have, a card
//too small for FAT or one that couldn't be written, KERNAL_RESULT_BAD_ADDRESS if szLabel isn't the program's memory.
extern "C" uint16	KernalFormat(const char* szPath, const char* szLabel);

//The kernal's memory.
struct SKernalMemoryInfo
{
	uint16	uiMainBanks;		//64KB banks of main memory, all of it.
	uint16	uiProcessBanks;		//Those processes can have, but the low banks.
	uint16	uiFreeBanks;		//Those of them no process has.
	uint32	uiHeapSize;			//The kernal's own heap (MPU RAM).
	uint32	uiHeapUsed;
	uint16	uiLowBanks;			//Window 0's lower 2MB, $01 to $1F, with a Memory Board there: only ever a program's heap,
	uint16	uiFreeLowBanks;		//given once the others are used up.  Those of them no process has.
};

extern "C" uint16	KernalMemoryInfo(SKernalMemoryInfo* psInfo);

//The program's heap: banks of main memory the kernal maps into it as it asks for them, from the first bank after the
//program's code and data (but never below KERNAL_HEAP_LOWEST_START) up to KERNAL_HEAP_END, where the maths tables start (KERNAL_MATH_MULT_ADDRESS to KERNAL_MATH_INVERT_ADDRESS +
//KERNAL_MATH_INVERT_SIZE).  The kernal says so in the block at KERNAL_HEAP_INFO_ADDRESS, which Libc65 reads; the
//banks of the program's UserHeapSize are already mapped when it starts.
#define KERNAL_HEAP_INFO_ADDRESS	0xFF0300
#define KERNAL_HEAP_MARKER			0x50414548		//"HEAP": the heap's banks are mapped as the program asks for them.
#define KERNAL_HEAP_LOWEST_START	0x200000		//Where the heap starts for a program that ends below it.
#define KERNAL_HEAP_END				0xFB0000		//The maths tables, $FB to $FE, then bank $FF, the program's, where this block is.
#define KERNAL_HEAP_BANK_SIZE		0x10000

struct SKernalHeapInfo
{
	uint32	uiMemorySize;	//+0   The end of the banks mapped at load (uiHeapStart + UserHeapSize), or 0.
	uint32	uiMarker;		//+4   KERNAL_HEAP_MARKER.
	uint32	uiHeapStart;	//+8   The first byte of the heap.
	uint32	uiHeapEnd;		//+12  One past its last.
};

//Maps uiBanks banks of the heap from the one at pvBank (the first byte of a bank) into the program, or none of them:
//KERNAL_RESULT_NO_MEMORY if that would take main memory's last free bank (the kernal keeps one for itself), and
//KERNAL_RESULT_BAD_ADDRESS if they aren't all the heap's.  Banks the program already has are left as they are.  What
//was in a bank before isn't cleared.
extern "C" uint16	KernalMapBanks(void* pvBank, uint16 uiBanks);

//Gives uiBanks banks of the heap from the one at pvBank back to the kernal (those the program has).
//KERNAL_RESULT_BAD_ADDRESS if they aren't all the heap's.
extern "C" uint16	KernalUnmapBanks(void* pvBank, uint16 uiBanks);

//Shared memory: whole banks of main memory several programs map, each at a bank of its heap it chooses, so the same
//block may be at different addresses in different programs: what is kept in it holds offsets from its start, not
//pointers.  A program shares memory with programs it starts by passing them the block's ID (as their argument, say).
//Choose banks the heap won't grow into (the highest below KERNAL_HEAP_END, for example): KernalMapBanks refuses a
//bank a shared block is mapped at.  The kernal frees a block when the last program mapping it unmaps it or ends.  Up
//to KERNAL_MAX_SHARED_BLOCKS blocks are shared at once, by programs on any processor of the Full Mainboard.  There are
//no locks: shared data needs single-writer structures.
#define KERNAL_MAX_SHARED_BLOCKS	8

//A new block of uiBanks banks, cleared, mapped from pvBank (the first byte of a bank); its ID (1 to
//KERNAL_MAX_SHARED_BLOCKS) in *puiShared.  KERNAL_RESULT_BAD_ADDRESS if the banks aren't all unmapped heap banks,
//KERNAL_RESULT_NO_MEMORY if there isn't the memory or a free block.
extern "C" uint16	KernalShareBanks(void* pvBank, uint16 uiBanks, uint8* puiShared);

//Maps block uiShared from pvBank.  KERNAL_RESULT_NOT_FOUND if there is no such block; KERNAL_RESULT_BAD_ADDRESS if
//its banks from pvBank's aren't all unmapped heap banks, or the program maps it already.
extern "C" uint16	KernalMapShared(uint8 uiShared, void* pvBank);

//Unmaps the block the program maps from pvBank (its first byte).  KERNAL_RESULT_BAD_ADDRESS if none starts there.
extern "C" uint16	KernalUnmapShared(void* pvBank);

//How the system calls reach the kernal: one block, which the kernal reads and writes in the program's memory.
#define KERNAL_SYSTEM_CALL_DIRECTORY		0
#define KERNAL_SYSTEM_CALL_FILE_WRITE		1
#define KERNAL_SYSTEM_CALL_FILE_DELETE		2
#define KERNAL_SYSTEM_CALL_MAKE_DIRECTORY	3
#define KERNAL_SYSTEM_CALL_MEMORY			4
#define KERNAL_SYSTEM_CALL_MAP_BANKS		5
#define KERNAL_SYSTEM_CALL_UNMAP_BANKS		6
#define KERNAL_SYSTEM_CALL_MATH_TABLES		7		//KernalLoadMathTables.
#define KERNAL_SYSTEM_CALL_SHARE			8		//KernalShareBanks: the ID goes in uiResult's first byte.
#define KERNAL_SYSTEM_CALL_MAP_SHARED		9
#define KERNAL_SYSTEM_CALL_UNMAP_SHARED		10
#define KERNAL_SYSTEM_CALL_UNMOUNT			11
#define KERNAL_SYSTEM_CALL_VOLUME			12
#define KERNAL_SYSTEM_CALL_FORMAT			13		//KernalFormat: uiAddress is the label, or 0.

struct SKernalSystemCall
{
	uint16	uiCall;			//+0   KERNAL_SYSTEM_CALL_*.
	uint16	uiIndex;		//+2   Directory and Volume: the entry.  Map and unmap banks, and share: how many.  Map shared: the ID.
	uint32	uiPath;			//+4   The path (in the program's memory), or 0.
	uint32	uiAddress;		//+8   Directory, Memory and Volume: where the answer goes.  File write: the bytes.  Map and unmap
							//     banks, share, map and unmap shared: the first bank's.
	uint32	uiLength;		//+12  File write: how many.
	uint32	uiResult;		//+16  Share: the ID.
};

extern "C" uint16	KernalSystemCall(SKernalSystemCall* psCall) noexcept;

//Has the kernal load the maths tables (KERNAL_MATH_*) unless they are loaded (UserMathTables.asm).  UserStart calls it
//in a program linked with them, and goes on if they couldn't be: the program then has whatever memory holds there.
extern "C" uint16	KernalLoadMathTables(void);

//Files by handle (UserFiles.cpp, COP 16).  A program opens a file and gets a handle, which the other calls take; the
//kernal closes the program's files when it ends.  Paths are full FAT paths ("\\TESTBASE\\Output\\A.txt"); Libc65's
//host.h joins relative ones to the program's folder.  Files are at most 4GB (FAT's), and offsets 32 bit.  At most
//KERNAL_MAX_OPEN_FILES are open at once among all the programs: each is a CFatFile and its cluster's buffer in the
//kernal's main memory heap (Kernal/Docs/hcp65/design/kernal.md, Open files).  TestBaseLib has up to 48 open at
//once.  A file is open any number of times for reading or once for writing: any other use of it, by handle or path, is
//KERNAL_RESULT_IN_USE, and so is deleting or renaming one that is open.
#define KERNAL_MAX_OPEN_FILES		64

#define KERNAL_FILE_READ			0x01		//KernalFileOpen's modes (Libc65's host.h's HOST_*).
#define KERNAL_FILE_WRITE			0x02
#define KERNAL_FILE_CREATE			0x04		//Create the file if it isn't there.
#define KERNAL_FILE_TRUNCATE		0x08		//Empty it.
#define KERNAL_FILE_APPEND			0x10		//Every write goes at its end.

#define KERNAL_SEEK_SET				0
#define KERNAL_SEEK_CURRENT			1
#define KERNAL_SEEK_END				2

#define KERNAL_FIND_NONE			0			//KernalFileFind's answers.
#define KERNAL_FIND_FILE			1
#define KERNAL_FIND_DIRECTORY		2

extern "C" uint16	KernalFileOpen(const char* szPath, uint16 uiMode, uint16* puiHandle);
extern "C" uint16	KernalFileClose(uint16 uiHandle);
//How many bytes were read or written is in *puiDone, fewer than uiLength at the file's end (a read) or when the card is
//full (a write).
extern "C" uint16	KernalFileReadHandle(uint16 uiHandle, void* pvDest, uint32 uiLength, uint32* puiDone);
extern "C" uint16	KernalFileWriteHandle(uint16 uiHandle, const void* pvSource, uint32 uiLength, uint32* puiDone);
extern "C" uint16	KernalFileSeek(uint16 uiHandle, uint32 uiOffset, uint16 uiOrigin);	//uiOffset is signed for KERNAL_SEEK_CURRENT and KERNAL_SEEK_END.
extern "C" uint16	KernalFileTell(uint16 uiHandle, uint32* puiPosition);
extern "C" uint16	KernalFileGetSize(uint16 uiHandle, uint32* puiSize);
extern "C" uint16	KernalFileTruncate(uint16 uiHandle, uint32 uiSize);		//Shorter or longer (with zeros); the position stays.
extern "C" uint16	KernalFileFlush(uint16 uiHandle);
extern "C" uint16	KernalFileRename(const char* szOld, const char* szNew);
extern "C" uint16	KernalRemoveDirectory(const char* szPath);						//An empty one.
extern "C" uint16	KernalFileTouch(const char* szPath);							//Made, or emptied.
extern "C" uint16	KernalFileFind(const char* szPath, uint16* puiFound, uint32* puiSize);	//KERNAL_FIND_*, and a file's size.
//The path of the program's own executable (as it was run: "\\TESTBASE\\TESTBASE.EXE") into szDest, which holds uiSize.
extern "C" uint16	KernalProgramPath(char* szDest, uint16 uiSize);

//How the file calls reach the kernal: one block, which the kernal reads and writes in the program's memory.
#define KERNAL_FILE_CALL_OPEN				0
#define KERNAL_FILE_CALL_CLOSE				1
#define KERNAL_FILE_CALL_READ				2
#define KERNAL_FILE_CALL_WRITE				3
#define KERNAL_FILE_CALL_SEEK				4
#define KERNAL_FILE_CALL_TELL				5
#define KERNAL_FILE_CALL_SIZE				6
#define KERNAL_FILE_CALL_TRUNCATE			7
#define KERNAL_FILE_CALL_FLUSH				8
#define KERNAL_FILE_CALL_RENAME				9
#define KERNAL_FILE_CALL_REMOVE_DIRECTORY	10
#define KERNAL_FILE_CALL_TOUCH				11
#define KERNAL_FILE_CALL_FIND				12
#define KERNAL_FILE_CALL_PROGRAM_PATH		13

struct SKernalFileCall
{
	uint16	uiCall;			//+0   KERNAL_FILE_CALL_*.
	uint16	uiHandle;		//+2   Open: the new file's (an answer).  Close to Flush: the file's.
	uint32	uiPath;			//+4   Open, Rename (the old), Remove directory, Touch, Find: the path (in the program's
							//     memory).  Program path: where it goes.
	uint32	uiAddress;		//+8   Read and Write: the bytes.  Rename: the new path.
	uint32	uiLength;		//+12  Read and Write: how many.  Open: KERNAL_FILE_* modes.  Seek: KERNAL_SEEK_*.  Program
							//     path: the room.
	uint32	uiOffset;		//+16  Seek: where.  Truncate: the size.
	uint32	uiResult;		//+20  Read and Write: how many.  Tell: the position.  Size and Find: the size.  Find: in
							//     uiHandle, KERNAL_FIND_*.
};

extern "C" uint16	KernalFileCall(SKernalFileCall* psCall) noexcept;

//Devices: the boards in the device sockets, through their drivers (the kernal's, or a driver it loaded from
//\OS\Drivers).  A program opens a unit of a board and gets a handle, which the other calls take; it has the whole
//board until it closes its last handle on it (or exits): no other program can open it meanwhile.  What a board's
//units, offsets, control codes and wait values mean is its driver's (HCP65SoundBoard.h for the sound board).
//
//Every program also has the standard handles, which it needn't open (and can't close): the console's input and output
//(the Video Board's text, or else the UART Board's TTL port; the PS2 Board's keyboard, or else that port).  Output is
//text, '\n' starting the next line.  Input is what is typed, without waiting (Read can give nothing) and without being
//shown: KernalDeviceWait with KERNAL_CONSOLE_WAIT_INPUT waits for it.  Enter is '\r', Backspace 8, and arrows and the
//like a VT100's escape sequences (ESC [ A is up).  Opened handles are from KERNAL_FIRST_DEVICE_HANDLE.
#define KERNAL_STANDARD_INPUT			0
#define KERNAL_STANDARD_OUTPUT			1
#define KERNAL_FIRST_DEVICE_HANDLE		2

//The console's control codes (KernalDeviceControl on KERNAL_STANDARD_OUTPUT).
#define KERNAL_CONSOLE_GET_COLUMNS		0
#define KERNAL_CONSOLE_GET_ROWS			1
#define KERNAL_CONSOLE_CLEAR			2		//The screen blank, the cursor at the top left.
#define KERNAL_CONSOLE_SET_MODE			3		//The Video Board's mode (VIDEO_MODE_* in HCP65VideoBoard.h): 0 80x30, 1 100x37, 2 128x48.
#define KERNAL_CONSOLE_SET_COLOUR		4		//Foreground (D0-D3) and background (D4-D6) of what is written next: KERNAL_COLOUR_*.

#define KERNAL_CONSOLE_WAIT_INPUT		0		//KernalDeviceWait on KERNAL_STANDARD_INPUT: something has been typed.

//The console's colours (a VGA's sixteen).  The background is one of the first eight.
#define KERNAL_COLOUR_BLACK				0
#define KERNAL_COLOUR_BLUE				1
#define KERNAL_COLOUR_GREEN				2
#define KERNAL_COLOUR_CYAN				3
#define KERNAL_COLOUR_RED				4
#define KERNAL_COLOUR_MAGENTA			5
#define KERNAL_COLOUR_BROWN				6
#define KERNAL_COLOUR_LIGHT_GREY		7
#define KERNAL_COLOUR_DARK_GREY			8
#define KERNAL_COLOUR_BRIGHT_BLUE		9
#define KERNAL_COLOUR_BRIGHT_GREEN		10
#define KERNAL_COLOUR_BRIGHT_CYAN		11
#define KERNAL_COLOUR_BRIGHT_RED		12
#define KERNAL_COLOUR_BRIGHT_MAGENTA	13
#define KERNAL_COLOUR_YELLOW			14
#define KERNAL_COLOUR_WHITE				15
#define KERNAL_CONSOLE_DEFAULT_COLOUR	KERNAL_COLOUR_LIGHT_GREY
#define KERNAL_DEVICE_SUCCESS			0
#define KERNAL_DEVICE_NOT_SUPPORTED		1		//The board's driver doesn't do that.
#define KERNAL_DEVICE_BAD_UNIT			2
#define KERNAL_DEVICE_IN_USE			3		//Another program has the board (or the unit) open.
#define KERNAL_DEVICE_NOT_OPEN			4
#define KERNAL_DEVICE_BAD_ARGUMENT		5
#define KERNAL_DEVICE_FAILED			6
#define KERNAL_DEVICE_TIMEOUT			7		//KernalDeviceWait: what it waited for didn't happen in time.
#define KERNAL_DEVICE_NOT_FOUND			8		//No such board, no driver for it, or no board at that index.
#define KERNAL_DEVICE_NO_HANDLES		9		//The kernal has no handles left.
#define KERNAL_DEVICE_BAD_HANDLE		10		//Not a handle of this program's.
#define KERNAL_DEVICE_NO_MEMORY			11		//SFTImageMake: not the memory for the image.

#define KERNAL_DEVICE_NAME_LENGTH		64
#define KERNAL_DEVICE_DRIVER_LENGTH		32
#define KERNAL_DEVICE_TICKS_PER_SECOND	KERNAL_TICKS_PER_SECOND		//KernalDeviceWait's ticks: the timer's.

//A board in a device socket (KernalDeviceInfo): its device ROM's description.  uiSlot is its socket; on Mainboard
//Full a board in MPU1's or MPU2's sockets has the processor's number above KERNAL_DEVICE_PROCESSOR_SHIFT (MPU1's
//socket 16 is $0110).  KernalDeviceOpen's index has the number of the processor whose board to open the same way
//(KERNAL_DEVICE_ON(1) + 0 is MPU1's first), and the handle it gives has the processor's number too: any program, on
//any processor, can use any board, and its calls go to the processor that has it.  A board on a processor that
//isn't up, or stops answering, gives KERNAL_DEVICE_NOT_FOUND.
#define KERNAL_DEVICE_PROCESSOR_SHIFT	8
#define KERNAL_DEVICE_SOCKET_MASK		0x00FF
#define KERNAL_DEVICE_ON(processor)		((uint16)((processor) << KERNAL_DEVICE_PROCESSOR_SHIFT))

struct SKernalDeviceInfo
{
	uint16	uiSlot;
	uint16	uiNumUnits;									//0 if it has no driver.
	uint16	uiRevision;
	uint16	uiOpen;										//Not 0: a program has it open.
	char	szName[KERNAL_DEVICE_NAME_LENGTH];
	char	szManufacturer[KERNAL_DEVICE_NAME_LENGTH];
	char	szDriverFile[KERNAL_DEVICE_DRIVER_LENGTH];	//The driver loaded for it from \OS\Drivers, "" if it is built in or none.
};

//The uiIndex'th board in the device sockets (from 0, in socket order: MPU0's, then on Mainboard Full MPU1's and
//MPU2's).  KERNAL_DEVICE_NOT_FOUND after the last.
extern "C" uint16	KernalDeviceInfo(uint16 uiIndex, SKernalDeviceInfo* psInfo);

//Whether a program has the uiIndex'th board made by szManufacturer called szName open (from 0, in socket order);
//false if there isn't one.
extern "C" bool		KernalDeviceIsOpen(const char* szManufacturer, const char* szName, uint16 uiIndex);

//Opens unit uiUnit of the uiIndex'th board made by szManufacturer called szName (from 0, in socket order).
//*puiHandle is the handle.
extern "C" uint16	KernalDeviceOpen(const char* szManufacturer, const char* szName, uint16 uiIndex, uint16 uiUnit, uint16* puiHandle);

//Opens uiCount units of any of the boards made by szManufacturer called szName, whichever nobody has (the program
//itself included: its own aren't given again), the first board's first: all of them, with a handle for each in
//puiHandles, or none.  uiProcessor is KERNAL_DEVICE_ON's: whose boards, MPU0's if 0.  Each handle is then as
//KernalDeviceOpen's.  It doesn't wait for units: KERNAL_DEVICE_IN_USE if there are too few free now,
//KERNAL_DEVICE_NOT_FOUND if the boards haven't that many, free or not.
extern "C" uint16	KernalDeviceAllocate(const char* szManufacturer, const char* szName, uint16 uiProcessor, uint16 uiCount, uint16* puiHandles);

//Closes the handle.  The unit is let go when the program's last handle on it is closed.
extern "C" uint16	KernalDeviceClose(uint16 uiHandle);

//Moves up to uiLength bytes between the program's memory and the unit at uiOffset.  *puiDone (if not NULL) is how
//many it moved: a unit that streams (a UART) moves what it has, which may be none.
extern "C" uint16	KernalDeviceRead(uint16 uiHandle, uint32 uiOffset, void* pvDest, uint32 uiLength, uint32* puiDone);
extern "C" uint16	KernalDeviceWrite(uint16 uiHandle, uint32 uiOffset, const void* pvSource, uint32 uiLength, uint32* puiDone);

//The driver's control uiCode with uiValue; *puiResult (if not NULL) is what it gives back.
extern "C" uint16	KernalDeviceControl(uint16 uiHandle, uint16 uiCode, uint32 uiValue, uint32* puiResult);

//Waits up to uiTicks (KERNAL_DEVICE_TICKS_PER_SECOND) for what uiValue says, sleeping.  KERNAL_DEVICE_TIMEOUT if it
//didn't happen.
extern "C" uint16	KernalDeviceWait(uint16 uiHandle, uint32 uiValue, uint16 uiTicks);


//How the device calls reach the kernal (UserDevices.cpp, COP 12 in UserCalls.asm): one block, which the kernal reads
//and writes in the program's memory.
#define KERNAL_DEVICE_CALL_INFO			0
#define KERNAL_DEVICE_CALL_OPEN			1
#define KERNAL_DEVICE_CALL_CLOSE		2
#define KERNAL_DEVICE_CALL_READ			3
#define KERNAL_DEVICE_CALL_WRITE		4
#define KERNAL_DEVICE_CALL_CONTROL		5
#define KERNAL_DEVICE_CALL_WAIT			6
#define KERNAL_DEVICE_CALL_ALLOCATE		7

struct SKernalDeviceCall
{
	uint16	uiCall;			//+0   KERNAL_DEVICE_CALL_*.
	uint16	uiHandle;		//+2   Open: the board's index.  Allocate: the processor's (KERNAL_DEVICE_ON).  Info: the index.
	uint16	uiUnit;			//+4   Allocate: how many.
	uint16	uiCode;			//+6   Control: the code.  Wait: the ticks.
	uint32	uiValue;		//+8   Read and Write: the offset.  Control and Wait: the value.  Allocate: the handles, in
							//     the program's memory.
	uint32	uiAddress;		//+12  Read, Write and Info: the program's memory.  Open and Allocate: the manufacturer.
	uint32	uiLength;		//+16  Read and Write: the length.  Open and Allocate: the name.
	uint32	uiResult;		//+20  Control: what it gives back.  Open: the handle.  Read and Write: the bytes moved.
};

extern "C" uint16	KernalDeviceCall(SKernalDeviceCall* psCall) noexcept;


//The screen: the picture the computer shows, which is the kernal's (it is drawn on the Video Board, and by a Blitter
//Board when there is one to give the drawing to).  It shows the console's text until a program asks for a mode
//(KernalScreenSetMode): then it is that program's picture until the program gives it back (KernalScreenSetText) or
//ends, and what is written to the console meanwhile isn't shown.  The console's keyboard is lent with the picture:
//the program can open the PS2 Board's port 1 while it has it (one that gives the picture back still holding it leaves
//the console reading the UART Board's TTL port until it lets it go).  KERNAL_DEVICE_IN_USE while another program has it;
//KERNAL_DEVICE_NOT_OPEN for what needs a mode from a program that hasn't set one.  The results are KERNAL_DEVICE_*.
//
//The picture is two frames: one is shown while the other is drawn, and KernalScreenFlip swaps them at the next
//vertical blank (KernalScreenWaitBlank waits for it).  A pixel is a byte at y x width + x in the frame being drawn
//(KernalScreenWrite, KernalScreenRead): the colour it shows is its palette's.  KernalScreenSetColours gives a palette
//the colours of an SFT palette record (HCP65SFT.h's SSFTPalette and its colours) at the indices the record has, leaving
//the others as they were; KERNAL_DEVICE_BAD_ARGUMENT if it isn't a palette record of this layout (its hash isn't
//looked at).  A pixel takes the palette set (KernalScreenSetPalette) as it is drawn.
//
//The palettes are the kernal's to give.  Palette KERNAL_SCREEN_WINDOW_PALETTE is the window palette, the colours windows
//and their components are drawn with: the kernal loads it at each mode, any program draws with it and none changes it.
//A program asks for a palette of its own (KernalScreenRequestPalette: the lowest free number, from 1) and only then
//can change its colours: KernalScreenSetColours is KERNAL_DEVICE_BAD_HANDLE for a palette the program doesn't hold.
//KernalScreenReleasePalette gives one back; they all go back when the program gives the picture back or ends (text's
//colours are the palettes, so nothing of them is left).  KERNAL_DEVICE_NO_HANDLES when none is free.
//
//Direct colour (HCP65VideoBoard.h's VIDEO_DIRECT_*): a pixel's palette number and index together are its colour, red
//in bits 0 to 4, green in 5 to 9 and blue + 4 in 10 to 14 of a word (KERNAL_SCREEN_PIXEL), because palettes
//KERNAL_SCREEN_DIRECT_PALETTE and up hold a ramp of colours.  KernalScreenStartDirect loads it:
//KERNAL_DEVICE_IN_USE while a program holds one of those palettes (a held palette is never moved), and while it is on
//only palettes under KERNAL_SCREEN_DIRECT_PALETTE are given.  A direct pixel is drawn as two bytes: its low in the
//pixels with no palette set (KernalScreenSetPalette(KERNAL_SCREEN_NO_PALETTE), KernalScreenWrite) and its high in the
//palette numbers at the same offset (KernalScreenWriteNumbers).  A word under KERNAL_SCREEN_PIXEL(0, 0, 0) is still a
//palette's pixel, so both kinds are in one picture.  KernalScreenStopDirect ends it.  It isn't a mode's: it stays
//through a change of mode, and ends with the picture.
#define KERNAL_SCREEN_640_480			0			//60Hz.
#define KERNAL_SCREEN_800_600			1
#define KERNAL_SCREEN_1024_768			2
#define KERNAL_SCREEN_320_240			3			//640 by 480's signal, each pixel shown as four.
#define KERNAL_SCREEN_NUM_MODES			4
#define KERNAL_SCREEN_NUM_PALETTES		128
#define KERNAL_SCREEN_WINDOW_PALETTE	0
#define KERNAL_SCREEN_DIRECT_PALETTE	16			//Direct colour's first.

//A direct pixel from its red and green of 0 to 31 and its blue of 0 to 27, and from a colour's of 0 to 255 each.
#define KERNAL_SCREEN_PIXEL(red, green, blue)	((uint16)((((blue) + 4) << 10) | ((green) << 5) | (red)))
#define KERNAL_SCREEN_RGB(red, green, blue)		KERNAL_SCREEN_PIXEL((red) >> 3, (green) >> 3, ((blue) * 28) >> 8)
#define KERNAL_SCREEN_NO_PALETTE		0xFF		//KernalScreenSetPalette: pixels keep the palette they have.

//A blit: an image drawn with its top left at (iX, iY).  The image is an opaque or a transparent SFT image (HCP65SFT.h)
//in the program's memory, of which no more than uiSize bytes are read.  What is outside the picture isn't drawn, nor
//with KERNAL_BLIT_CLIP what is outside the rectangle from (iClipLeft, iClipTop) to just before (iClipRight,
//iClipBottom).  KERNAL_DEVICE_BAD_ARGUMENT for what isn't an image or is cut short (what came before the fault has
//been drawn).
//
//With KERNAL_BLIT_SPANS (and KERNAL_BLIT_CLIP) an opaque image is drawn only inside a span of each row of the clip
//rectangle: uiSpans is the address of a pair of words for each of its rows from the top, the first pixel across the
//rectangle drawn and the one just past the last (the same for none).  It is how what a sprite covered is drawn again
//from a picture: only the part of each row that the sprite was in, a copy a row.  A transparent image ignores it.
//
//With KERNAL_BLIT_IMAGE uiImage is an image's handle (KernalScreenAddImage) and uiSize isn't used: its rows are drawn
//as the image's flags say, each pixel with the image's palette unless that is KERNAL_SCREEN_NO_PALETTE.  Clipping and
//spans are as for an SFT image.  KERNAL_DEVICE_BAD_HANDLE for a handle that isn't the program's;
//KERNAL_DEVICE_BAD_ARGUMENT for an image whose memory the program no longer has (what came before has been drawn).
//
//An image can be drawn scaled with KERNAL_BLIT_SCALED: at uiWidth by uiHeight (1 to 32767 each), each pixel drawn the
//image's nearest to it, by the Graphics Board.  KERNAL_BLIT_MIRROR_X draws it right to left and KERNAL_BLIT_MIRROR_Y
//bottom to top, scaled or not.  Spans aren't used.  KERNAL_DEVICE_NOT_FOUND without a Graphics Board (its driver,
//\OS\Drivers\GRAPHICS.DRV); KERNAL_DEVICE_BAD_ARGUMENT for these with an SFT, or a size of 0.
//
//A fill (KERNAL_BLIT_FILL, KernalScreenFill) makes the uiWidth by uiHeight pixels from (iX, iY) that are in the picture
//(and the clip rectangle) the pixel in uiImage: its low byte, with the palette set; or with KERNAL_BLIT_DIRECT both its
//bytes, the high one its palette number, whatever palette is set (a direct pixel, KERNAL_SCREEN_PIXEL).
//
//With KERNAL_BLIT_MEMORY nothing is drawn: uiSize bytes of the program's own memory at uiSpans are copied from its
//memory at uiImage (KernalScreenCopyMemory), or with KERNAL_BLIT_FILL made uiImage's low byte (KernalScreenFillMemory),
//for a program that draws in a buffer of its own.  The two mustn't overlap.  KERNAL_DEVICE_BAD_ARGUMENT for memory the
//program hasn't, or that is in its low banks (the boards can't reach them).
//
//Fills and these copies are the Graphics Board's if there is one (a fill is one byte read for every byte written), a
//copy the Blitter Board's before that, and the processor's with neither.
#define KERNAL_BLIT_CLIP				0x0001
#define KERNAL_BLIT_SPANS				0x0002
#define KERNAL_BLIT_IMAGE				0x0004
#define KERNAL_BLIT_SCALED				0x0008
#define KERNAL_BLIT_MIRROR_X			0x0010
#define KERNAL_BLIT_MIRROR_Y			0x0020
#define KERNAL_BLIT_FILL				0x0040
#define KERNAL_BLIT_DIRECT				0x0080
#define KERNAL_BLIT_MEMORY				0x0100

struct SKernalBlit
{
	uint32	uiImage;		//+0   The image; a fill's pixel; a copy's source.
	uint32	uiSize;			//+4   The image's bytes; KERNAL_BLIT_MEMORY: how many bytes.
	int16	iX;				//+8
	int16	iY;				//+10
	uint16	uiFlags;		//+12  KERNAL_BLIT_*.
	int16	iClipLeft;		//+14
	int16	iClipTop;		//+16
	int16	iClipRight;		//+18
	int16	iClipBottom;	//+20
	uint32	uiSpans;		//+22  KERNAL_BLIT_SPANS: each row's span, two words a row.  KERNAL_BLIT_MEMORY: where the bytes go.
	uint16	uiWidth;		//+26  KERNAL_BLIT_SCALED: the size it is drawn at.  KERNAL_BLIT_FILL: the rectangle's.
	uint16	uiHeight;		//+28
};

extern "C" uint16	KernalScreenSetMode(uint16 uiMode);
extern "C" uint16	KernalScreenSetText(void);
extern "C" uint16	KernalScreenGetSize(uint16* puiWidth, uint16* puiHeight);
extern "C" uint16	KernalScreenBlit(const SKernalBlit* psBlit);
extern "C" uint16	KernalScreenFill(int16 iX, int16 iY, uint16 uiWidth, uint16 uiHeight, uint16 uiPixel, bool bDirect);
extern "C" uint16	KernalScreenCopyMemory(void* pvDest, const void* pvSource, uint32 uiLength);
extern "C" uint16	KernalScreenFillMemory(void* pvDest, uint8 uiValue, uint32 uiLength);
extern "C" uint16	KernalScreenFlip(void);
extern "C" uint16	KernalScreenWaitBlank(uint16 uiTicks);
extern "C" uint16	KernalScreenSetColours(uint16 uiPalette, const void* pvPalette);
extern "C" uint16	KernalScreenSetPalette(uint16 uiPalette);
extern "C" uint16	KernalScreenWrite(uint32 uiOffset, const void* pvSource, uint32 uiLength);
extern "C" uint16	KernalScreenRead(uint32 uiOffset, void* pvDest, uint32 uiLength);
extern "C" uint16	KernalScreenRequestPalette(uint16* puiPalette);
extern "C" uint16	KernalScreenReleasePalette(uint16 uiPalette);
extern "C" uint16	KernalScreenStartDirect(void);
extern "C" uint16	KernalScreenStopDirect(void);
extern "C" uint16	KernalScreenWriteNumbers(uint32 uiOffset, const void* pvSource, uint32 uiLength);
extern "C" uint16	KernalScreenReadNumbers(uint32 uiOffset, void* pvDest, uint32 uiLength);

//Images: a picture of uiWidth by uiHeight pixels, a byte each, a row after another, in the program's own memory at
//pvPixels, which the kernal is given a handle to so that blits can draw it (KERNAL_BLIT_IMAGE) by the Blitter or the
//Graphics Board.  HCP65SFT.h's SFTImageMake makes one from an SFT image.  The image stays the program's memory: the
//kernal keeps only where it is, its size, its flags (KERNAL_IMAGE_*) and the palette its pixels are drawn with
//(KERNAL_SCREEN_NO_PALETTE: the one set).  A transparent image's pixels that are 0 aren't drawn.  If the program frees
//or changes the memory, what is drawn is what is there.  KernalScreenRemoveImage takes the handle back and gives where
//the image is (*ppvPixels, if it isn't NULL), for the program to free.  A program can have images without having the
//picture; its handles go when it ends.  KERNAL_DEVICE_NO_HANDLES if the kernal has KERNAL_SCREEN_MAX_IMAGES already;
//KERNAL_DEVICE_BAD_ARGUMENT for a size of 0 or memory the program hasn't; KERNAL_DEVICE_BAD_HANDLE for a handle that
//isn't the program's (one taken back, or another program's).
//
//A direct colour image (KERNAL_IMAGE_DIRECT) is two planes, uiWidth by uiHeight bytes each, one after the other at
//pvPixels: its pixels' low bytes (their indices), then their high bytes (their palette numbers).  A blit draws both,
//whatever palette is set, so its pixels can be direct pixels or palettes' pixels.  It is opaque, and isn't scaled or
//mirrored: KERNAL_DEVICE_BAD_ARGUMENT for a blit that asks.
#define KERNAL_SCREEN_MAX_IMAGES		64
#define KERNAL_IMAGE_TRANSPARENT		0x0001
#define KERNAL_IMAGE_DIRECT				0x0002

extern "C" uint16	KernalScreenAddImage(const void* pvPixels, uint16 uiWidth, uint16 uiHeight, uint16 uiFlags, uint16 uiPalette, uint16* puiImage);
extern "C" uint16	KernalScreenRemoveImage(uint16 uiImage, void** ppvPixels);

//What a mouse did (HCP65PS2Board.h's mouse events): how far it moved, in its counts (iY down the screen), its wheel's
//turns (towards the hand positive), its buttons as they were after it (PS2_MOUSE_PACKET_LEFT, _RIGHT and _MIDDLE's
//bits), those that went down and up, and where the mouse's place was when it happened (after its movement).
struct SKernalPointerEvent
{
	int16	iX;				//+0
	int16	iY;				//+2
	int8	iWheel;			//+4
	uint8	uiButtons;		//+5
	uint8	uiPressed;		//+6
	uint8	uiReleased;		//+7
	int16	iPlaceX;		//+8
	int16	iPlaceY;		//+10
};

//The pointer: the mouse in the PS2 Board's port 2, which the kernal reads for the program with the picture.
//The kernal starts it at boot if a mouse is in MPU0's PS2 Board's port 2: it takes the port for good (no program can open
//it) and has the mouse send what it does as events (HCP65PS2Board.h), which come in its interrupt, so none is lost while
//the program is busy.  KernalScreenStartPointer puts it in the middle of the picture the first time (later calls do
//nothing), and without a mouse at boot starts one plugged in since, taking the port then.  With nothing in the port it
//gives up at once, KERNAL_DEVICE_FAILED, as for something that isn't a mouse (which can take up to two seconds), and the
//port is left as it was.  KERNAL_DEVICE_NOT_FOUND without a PS2 Board on MPU0; KERNAL_DEVICE_IN_USE while a program has
//port 2 open.
//
//The pointer's place is in the picture: it starts in the middle, moves as far as the mouse does, a count a pixel, and
//stays in the picture, kept when the mode changes (or moved to the nearest place in the new picture).
//KernalScreenGetPointer says where it is.  KernalScreenReadPointer takes up to uiMax of the events that have come since
//the last read, oldest first, without waiting, and says how many it took (*puiRead): the kernal keeps 16, and a
//movement with no change of the buttons is added to the last if that had none either, so the clicks are in order and
//the movement between them is added up (its place the last's); while 16 wait, what comes is added to the last.  The events wait while no
//program has the picture, and those that wait when another program sets a mode, or when text is set, go.
//
//The kernal draws the pointer, in the frame shown, as it moves: a program doesn't draw it, and never finds it in its
//frame (KernalScreenRead or a blit there; it is put in the frame a flip shows, and taken out again after).  It is
//hidden until KernalScreenShowPointer(true), and hidden again when the picture changes hands or goes back to text.
//KernalScreenSetPointerImage makes it a transparent image of the program's (KernalScreenAddImage: not direct colour,
//drawn with its palette, or palette 0 if it has none), copied, its hot spot (the pixel at the place) at (uiSpotX,
//uiSpotY).  The kernal moves it in the vertical blank, so the image must be one it can move in a blank of the mode: up
//to 16 by 16 in 640 by 480 and 320 by 240, 10 by 10 in 800 by 600 and 11 by 11 in 1024 by 768 at 20MHz (HCP65VideoBoard.h's
//VIDEO_POINTER_MOST).  KERNAL_DEVICE_BAD_ARGUMENT for an image it can't be, or a hot spot outside it; a mode that can't
//move the image has the arrow again.  Image 0 is the kernal's arrow, its hot spot its tip, which it is until set and
//again when the picture changes hands.
//
//These are the picture's: KERNAL_DEVICE_NOT_OPEN for a program without it, or before the pointer is started (but for
//KernalScreenSetPointerImage).
extern "C" uint16	KernalScreenStartPointer(void);
extern "C" uint16	KernalScreenGetPointer(int16* piX, int16* piY);
extern "C" uint16	KernalScreenReadPointer(SKernalPointerEvent* psEvents, uint16 uiMax, uint16* puiRead);
extern "C" uint16	KernalScreenShowPointer(bool bShow);
extern "C" uint16	KernalScreenSetPointerImage(uint16 uiImage, uint8 uiSpotX, uint8 uiSpotY);


//How the screen calls reach the kernal (UserScreen.cpp, COP 14 in UserCalls.asm): one block in the program's memory.
#define KERNAL_SCREEN_CALL_SET_MODE		0
#define KERNAL_SCREEN_CALL_SET_TEXT		1
#define KERNAL_SCREEN_CALL_GET_SIZE		2
#define KERNAL_SCREEN_CALL_BLIT			3
#define KERNAL_SCREEN_CALL_FLIP			4
#define KERNAL_SCREEN_CALL_WAIT_BLANK	5
#define KERNAL_SCREEN_CALL_SET_COLOURS	6
#define KERNAL_SCREEN_CALL_SET_PALETTE	7
#define KERNAL_SCREEN_CALL_WRITE		8
#define KERNAL_SCREEN_CALL_READ			9
#define KERNAL_SCREEN_CALL_ADD_IMAGE	10
#define KERNAL_SCREEN_CALL_REMOVE_IMAGE	11
#define KERNAL_SCREEN_CALL_REQUEST_PALETTE	12
#define KERNAL_SCREEN_CALL_RELEASE_PALETTE	13
#define KERNAL_SCREEN_CALL_SET_DIRECT	14
#define KERNAL_SCREEN_CALL_WRITE_NUMBERS	15
#define KERNAL_SCREEN_CALL_READ_NUMBERS	16
#define KERNAL_SCREEN_CALL_START_POINTER	17
#define KERNAL_SCREEN_CALL_GET_POINTER	18
#define KERNAL_SCREEN_CALL_READ_POINTER	19
#define KERNAL_SCREEN_CALL_SHOW_POINTER	20
#define KERNAL_SCREEN_CALL_SET_POINTER_IMAGE	21

struct SKernalScreenCall
{
	uint16	uiCall;			//+0   KERNAL_SCREEN_CALL_*.
	uint16	uiValue;		//+2   The mode, the palette or the ticks.  Add Image: the palette; Remove Image and Set Pointer
							//     Image: the handle.  Set Direct and Show Pointer: 1 to start it, 0 to stop.
	uint32	uiOffset;		//+4   Write and Read (and the Numbers'): the first pixel.  Add Image: the width, and the height in its
							//     high word.  Set Pointer Image: the hot spot's x, and y in the next byte.
	uint32	uiAddress;		//+8   The program's memory: the blit, the colours, the pixels or the pointer's events.
	uint32	uiLength;		//+12  Write and Read: the pixels.  Add Image: the flags.  Read Pointer: the most events.
	uint32	uiResult;		//+16  Get Size: the width, and the height in its high word.  Add Image: the handle; Remove
							//     Image: where the image is.  Request Palette: the palette.  Get Pointer: x, and y in
							//     its high word.  Read Pointer: the events read.
};

extern "C" uint16	KernalScreenCall(SKernalScreenCall* psCall) noexcept;


#endif // __HCP65_USER_H__

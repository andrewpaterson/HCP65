#ifndef __KERNAL_PROCESS_H__
#define __KERNAL_PROCESS_H__
#include "BaseLib/PrimitiveTypes.h"
#include "User/HCP65User.h"
#include "Kernal.h"


#define KERNAL_FIRST_PROCESS_ID		0xFF		//The start up program's.  Others get the highest free ID (KernalScheduler.h).
#define KERNAL_REMAP_TABLE			0x070000	//MPU RAM: a 256 byte page of physical banks per process ID.
#define KERNAL_USER_STACK_TOP		0xEFFF		//In the process's bank 0.
#define KERNAL_USER_MEMORY_SIZE		0xFF0300	//Where Libc65 reads the memory size, HCP65User.h's SKernalHeapInfo (a process address).
#define KERNAL_VECTORS				0x00FFE0	//The vectors, $FFE0 to $FFFF of bank 0: the kernal's, and a copy in every process's.
#define KERNAL_VECTORS_SIZE			0x20

//Canaries in the process's bank 0, which the loader writes and each kernal call looks at (KernalCheckCanaries): one at
//the bottom of the bank, where a NULL pointer's reads and writes land (UserStart puts the direct page above it), and one
//at the bottom of the stack's room, which a stack that grows too far writes over first.
#define KERNAL_USER_NULL_CANARY		0x000000
#define KERNAL_USER_DIRECT_PAGE		0x000100	//HCP65/User/UserStart.asm's USER_DIRECT_PAGE.
#define KERNAL_USER_STACK_CANARY	0x000200
#define KERNAL_CANARY_SIZE			8

//COP n: A is the address of the call's arguments on the process's stack (UserCalls.asm and HCP65User.h).
#define KERNAL_CALL_EXIT			0			//A is the exit code.  Doesn't return.
#define KERNAL_CALL_PUT_VALUE		1
#define KERNAL_CALL_EXECUTE			2
															//3 was the argument (SKernalCommandLine now).
#define KERNAL_CALL_FILE_SIZE		4
#define KERNAL_CALL_FILE_LOAD		5
#define KERNAL_CALL_FILE_READ		11			//Part of a file: the path, the offset, the destination and the size.
#define KERNAL_CALL_DEVICE			12			//A device call's block (KernalDeviceCalls.h).  6 to 10 were the sound board's.
#define KERNAL_CALL_SYSTEM			13			//A system call's block (KernalSystemCalls.h).
#define KERNAL_CALL_SCREEN			14			//A screen call's block (KernalScreen.h).
#define KERNAL_CALL_BREAK			15			//A failed check (Libc65's __Break), a debugger told where: ends the process
												//with exit code KERNAL_BREAK_EXIT_CODE, or with the argument
												//KERNAL_BREAK_GO_ON and no debugger watching returns 0, the process goes on.
#define KERNAL_BREAK_EXIT_CODE		0xFFFF		//-1.
#define KERNAL_BREAK_END			0			//The break call's argument: end the process.
#define KERNAL_BREAK_GO_ON			1			//Go on unless a debugger watches (TestLib's, so a run counts its failures).
#define KERNAL_CALL_FILE			16			//A file call's block (KernalFiles.h).
#define KERNAL_CALL_COPIED			17			//The copier's (KernalCopier.h), not a process's: it has moved its span.
#define KERNAL_CALL_PROGRAM			18			//A program call's block (HCP65User.h's SKernalProgramCall).
#define KERNAL_CALL_THREAD			19			//A thread call's block (HCP65User.h's SKernalThreadCall).
#define KERNAL_CALL_YIELD			20			//No arguments: the rest of the turn to another (HCP65User.h's KernalYield).
#define KERNAL_CALL_WAIT_ADDRESS	21			//The word's address, the value it must hold, the ticks (KernalWaitOnAddress).
#define KERNAL_CALL_WAKE_ADDRESS	22			//The word's address, how many to wake (KernalWakeAddress).

//Call results (KERNAL_RESULT_* in HCP65User.h).
#define KERNAL_PROCESS_NONE				0
#define KERNAL_PROCESS_NOT_FOUND		1
#define KERNAL_PROCESS_BAD_FILE			2
#define KERNAL_PROCESS_NO_MEMORY		3
#define KERNAL_PROCESS_NO_ENTRY			4
#define KERNAL_PROCESS_EXITED			5
#define KERNAL_PROCESS_NO_PROCESS		6
#define KERNAL_PROCESS_BAD_ADDRESS		7
#define KERNAL_PROCESS_STACK_OVERFLOW	9
#define KERNAL_PROCESS_NULL_WRITE		10
#define KERNAL_PROCESS_ENDED			14		//The waiter was asked to end (KernalEndProcess).
#define KERNAL_PROCESS_RUNNING			15		//A wait for a process that hadn't ended in time.
#define KERNAL_PROCESS_NOT_CHILD		16		//A wait for a process that isn't the caller's child.
#define KERNAL_PROCESS_NOT_FOREGROUND	17		//The caller hasn't the console's foreground to give.
#define KERNAL_PROCESS_NO_PROCESSOR		18		//A start on a processor that isn't up, or didn't answer.
#define KERNAL_PROCESS_NO_CLOCK			19		//A time call with no clock, or one not set (KernalClock.h).
#define KERNAL_PROCESS_BAD_TIME			20		//A time or zone the clock doesn't keep.
#define KERNAL_PROCESS_IN_USE			21		//A program has the file open for writing (KernalOpenResult).
#define KERNAL_PROCESS_BAD_ARGUMENTS	22		//A command line KERNAL_COMMAND_LINE_SIZE or longer, or not in the caller's memory.
#define KERNAL_PROCESS_BAD_ACCESS		23		//It read or wrote a bank it hasn't (KernalTakeBadAccess).


//The user registers a COP saved and what the kernal call asks for; Start.asm uses its layout (all 16 bit words).
struct SKernalCall
{
	uint16	uiA;			//+0
	uint16	uiX;			//+2
	uint16	uiY;			//+4
	uint16	uiUserS;		//+6
	uint16	uiUserD;		//+8
	uint16	uiUserDBR;		//+10
	uint16	uiKernalS;		//+12  The kernal's stack while the process runs (KernalEnterUser saves it); its calls run below it.
	uint16	uiExit;			//+14  Set by the exit call (KERNAL_PROCESS_EXITED) or a changed canary (KERNAL_PROCESS_STACK_OVERFLOW,
							//     KERNAL_PROCESS_NULL_WRITE) or a bad access (KERNAL_PROCESS_BAD_ACCESS): COP returns to whoever
							//     ran the process.
	uint16	uiExitCode;		//+16
};


//What a process's call leaves while another runs (KernalScheduler.cpp keeps one for each): the running call's
//registers and the globals that go with them.
struct SKernalCallState
{
	SKernalCall	sCall;
	uint8*		puiArguments;
	uint32*		puiCanaries;
	uint16		uiStackCanary;		//Where its stack's canary is in its bank 0 (KERNAL_USER_STACK_CANARY for a program's main
									//stack without threads; a thread's is at the bottom of its stack).
	bool		bKernalCopy;
	int32		iThreadDelta;		//Its thread_local data's distance from the linked copy, 0 for main (T6): written at
									//KERNAL_THREAD_DELTA_ADDRESS in its bank 0 as it is switched to.
};


extern "C" SKernalCall	gsKernalCall;

extern "C" void		KernalEnterUser(void) noexcept;		//Start.asm: RTI into the process; returns when it exits.
extern "C" void		KernalCopCall(void);		//Called by Start.asm's COP handler.
extern "C" KERNAL_NO_INLINE uint16	KernalCallProgram(uint32 uiAddress);	//A seldom entry (Kernal.h): the program calls.

uint16	KernalRunExecutable(const char* szPath, const char* szArguments, uint16* puiExitCode);
bool	KernalRunForwardedCall(uint8 uiProcess, uint8 uiCall, const uint8* puiPage, SKernalCall* psRegisters, uint16 uiCaller);
bool	KernalForwardRunningCall(uint8 uiTo, uint32 uiTicks);
bool	KernalForwardCallAgain(uint8 uiTo, uint8 uiCall, SKernalCall* psRegisters, uint32 uiTicks);
void	KernalFreeCallerResources(uint16 uiCaller);
uint16	KernalLoadProcess(const char* szPath, const uint8* puiBytes, uint32 uiSize, const char* szArguments, uint8 uiProcess, SKernalCallState* psState);
void	KernalFreeProcessResources(uint8 uiProcess, uint16 uiExitCode);
void	KernalSaveCallState(SKernalCallState* psState);
void	KernalLoadCallState(const SKernalCallState* psState, uint8 uiProcess);
void	KernalThreadState(uint16 uiBottom, uint16 uiTop, uint32 uiStart, uint32 uiEntry, uint32 uiArgument, int32 iThreadDelta, SKernalCallState* psState);
void	KernalClearUser(uint16 uiOffset, uint16 uiBytes);
void	KernalMoveStackCanary(SKernalCallState* psState, uint16 uiOffset);
bool	KernalUserInterruptsOff(void);
void	KernalCountProcessBanks(uint16* puiProcessBanks, uint16* puiFreeBanks);
uint16	KernalMapHeapBanks(uint32 uiAddress, uint16 uiBanks);
uint16	KernalUnmapHeapBanks(uint32 uiAddress, uint16 uiBanks);
uint16	KernalShareBanks(uint32 uiAddress, uint16 uiBanks, uint8* puiShared);
uint16	KernalMapShared(uint8 uiShared, uint32 uiAddress);
uint16	KernalUnmapShared(uint32 uiAddress);
uint16	KernalSatelliteShared(bool bMake, uint8 uiData, uint8* puiShared);
void	KernalDropShared(uint8 uiShared);

//The running process's memory, for drivers: a process address's physical address and how much of its bank is left
//(NULL for an address in a low bank, KernalMemory.h's KERNAL_BANK_LOW, which kernel mode can't reach), and copies to
//and from it (false if the process hasn't all of the banks), which reach low banks through the copier.  While KernalSetKernalCopy(true) they take
//kernal addresses as they are instead: the console gives drivers its own buffers that way.
uint8	KernalCurrentProcess(void);
void	KernalSetKernalCopy(bool bKernal);
uint8*	KernalUserPointer(uint32 uiAddress, uint32* puiInBank);
bool	KernalCopyToUser(uint32 uiAddress, const uint8* puiSource, uint32 uiLength);
bool	KernalCopyFromUser(uint8* puiDest, uint32 uiAddress, uint32 uiLength);
bool	KernalUserString(uint32 uiAddress, char* szDest, uint16 uiMax);
uint8*	KernalUserLowToBounce(uint32 uiAddress, uint32 uiLength, uint32* puiRun);

//For a driver whose KernalUserPointer gave NULL because the memory is in a low bank: up to KERNAL_USER_BOUNCE_SIZE
//bytes at uiAddress in the bounce buffer, one after another (NULL if the process hasn't them all); and whether the
//process has the memory at uiAddress at all, low or not.  The bounce buffer holds one span at a time: the next call
//that uses it (any copy to or from a low bank) overwrites it.
#define KERNAL_USER_BOUNCE_SIZE		0x8000
uint8*	KernalUserToBounce(uint32 uiAddress, uint32 uiLength);
bool	KernalUserMapped(uint32 uiAddress, uint32* puiInBank);

//For the file calls (KernalFiles.h): pcFile's next uiLength bytes into the running process's memory at uiAddress, and
//the path the running process was run as.
class CFatFile;
class CAbstractFile;
uint16		KernalReadToUser(CAbstractFile* pcFile, uint32 uiAddress, uint32 uiLength);
uint16		KernalReadFatToUser(CFatFile* pcFile, uint32 uiAddress, uint32 uiLength);
const char*	KernalProcessPath(void);
const char*	KernalProcessPathOf(uint8 uiProcess);

//A placed object (an executable, a coprocessor program) read into kernal memory at puiBase, each section at puiBase plus
//its address, its bss cleared; every section must end at or below uiLimit.  KERNAL_PROCESS_NONE, _NOT_FOUND, _BAD_FILE
//or _BAD_ADDRESS.  The Coprocessor Board's driver's.
uint16		KernalLoadPlacedObject(const char* szPath, uint8* puiBase, uint32 uiLimit);

//A board's memory (uiBanks physical banks from uiPhysical) mapped into a process's unmapped heap banks below the maths
//tables, and taken out again (KernalProcess.cpp).  The Coprocessor Board's driver's (Map).
uint16		KernalMapDeviceBanks(uint8 uiProcess, uint8 uiPhysical, uint16 uiBanks, uint32* puiAddress);
void		KernalUnmapDeviceBanks(uint8 uiProcess, uint32 uiAddress, uint8 uiPhysical, uint16 uiBanks);


#endif // __KERNAL_PROCESS_H__

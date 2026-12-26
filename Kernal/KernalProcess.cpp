#include <stdlib.h>
#include <string.h>
#include "BaseLib/MemoryFile.h"
#include "BaseLib/ChunkFile.h"
#include "BaseLib/FatFile.h"
#include "BaseLib/FatAbstractFile.h"
#include "Assembler65Lib/Asm65Object.h"
#include "KernalDevices.h"
#include "Kernal.h"
#include "KernalProcess.h"
#include "KernalDriverLoader.h"
#include "KernalInterrupts.h"
#include "KernalDriver.h"
#include "KernalDeviceCalls.h"
#include "KernalDebug.h"
#include "KernalMemory.h"
#include "KernalCopier.h"
#include "KernalStartUp.h"
#include "KernalSystemCalls.h"
#include "KernalScreen.h"
#include "KernalClock.h"
#include "KernalProcessors.h"
#include "KernalFiles.h"
#include "KernalVolumes.h"
#include "KernalScheduler.h"
#include "User/HCP65User.h"


#define KERNAL_PROCESS_ENTRY_SYMBOL		"UserStart"
#define KERNAL_PROCESS_HEAP_SYMBOL		"UserHeapSize"
#define KERNAL_PROCESS_STATUS			0x30		//The process starts with 8 bit registers and interrupts on.
#define KERNAL_STATUS_I					0x04		//P's interrupt disable bit.
#define KERNAL_MAX_PATH					KERNAL_PROGRAM_PATH_LENGTH
#define KERNAL_PROGRAM_CALL_RESULT		16		//SKernalProgramCall's uiResult.


#define KERNAL_REMAP_PAGE_SIZE		256			//A process's page of the remap table: an entry for each of its banks.

//Banks every process gets: 0 (its stack and direct page) and $FF (where Libc65 reads its heap block).
static const uint8 gauiKernalProcessBanks[] = { 0x00, 0xFF };



SKernalCall			gsKernalCall;
static uint8		guiKernalProcess;							//The process running (or calling), 0 for none.
static char			gaszKernalProcessPaths[KERNAL_NUM_PROCESS_PAGES][KERNAL_MAX_PATH];	//Each's path, as it was run, by ID less
																//KERNAL_PROCESS_BASE_ID.
static uint8		gauiKernalHeapBanks[KERNAL_NUM_PROCESS_PAGES];	//Each process's heap's first bank (the loader's), by ID
																//less KERNAL_PROCESS_BASE_ID.
static bool			gbKernalCopy;								//User addresses are kernal addresses (KernalSetKernalCopy).
static uint8*			gpuiKernalArguments;					//The call's arguments, on the process's stack in its bank 0.


//////////////////////////////////////////////////////////////////////////
//
// A process's page of the remap table: entry n is the physical bank its
// bank n is.
//
//////////////////////////////////////////////////////////////////////////
static uint8* KernalRemapPage(uint8 uiProcess)
{
	return (uint8*)(KERNAL_REMAP_TABLE + ((uint32)uiProcess << 8));
}


//////////////////////////////////////////////////////////////////////////
//
// The process running (or calling the kernal), 0 for none.
//
//////////////////////////////////////////////////////////////////////////
uint8 KernalCurrentProcess(void)
{
	return guiKernalProcess;
}


//////////////////////////////////////////////////////////////////////////
//
// The running process's path, as KernalRunExecutable was given it.
//
//////////////////////////////////////////////////////////////////////////
const char* KernalProcessPath(void)
{
	return KernalProcessPathOf(guiKernalProcess);
}


//////////////////////////////////////////////////////////////////////////
//
// uiProcess's path, as it was run ("" for the kernal).
//
//////////////////////////////////////////////////////////////////////////
const char* KernalProcessPathOf(uint8 uiProcess)
{
	if (uiProcess < KERNAL_PROCESS_BASE_ID)
	{
		return "";
	}
	return gaszKernalProcessPaths[uiProcess - KERNAL_PROCESS_BASE_ID];
}


//////////////////////////////////////////////////////////////////////////
//
// While bKernal, the copies to and from the running process take kernal
// addresses: for the kernal's own calls to drivers.
//
//////////////////////////////////////////////////////////////////////////
void KernalSetKernalCopy(bool bKernal)
{
	gbKernalCopy = bKernal;
}


//////////////////////////////////////////////////////////////////////////
//
// The physical main memory address of the running process's address, and
// how many bytes from it are in the same bank.  NULL if the process has no
// such bank, or it is a low bank (kernel mode can't reach it: the copies
// go through the copier).
//
//////////////////////////////////////////////////////////////////////////
uint8* KernalUserPointer(uint32 uiAddress, uint32* puiInBank)
{
	uint8	uiBank;

	if (gbKernalCopy)
	{
		if (puiInBank)
		{
			*puiInBank = 0x10000 - (uiAddress & 0xFFFF);
		}
		return (uint8*)uiAddress;
	}
	uiBank = KernalRemapPage(guiKernalProcess)[(uiAddress >> 16) & 0xFF];
	if ((uiBank == 0) || (gauiKernalBanks[uiBank] == KERNAL_BANK_LOW))
	{
		return NULL;
	}
	if (puiInBank)
	{
		*puiInBank = 0x10000 - (uiAddress & 0xFFFF);
	}
	return (uint8*)(((uint32)uiBank << 16) | (uiAddress & 0xFFFF));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static uint8* KernalUserAddress(uint32 uiAddress)
{
	return KernalUserPointer(uiAddress, NULL);
}


//What the canaries are (KERNAL_USER_NULL_CANARY, KERNAL_USER_STACK_CANARY): the same as two words, low byte first,
//which is how KernalCheckCanaries compares them.
static const uint8	gauiKernalCanary[KERNAL_CANARY_SIZE] = { 0xA5, 0x5A, 0xC3, 0x3C, 0x96, 0x69, 0x0F, 0xF0 };
#define KERNAL_CANARY_LOW			0x3CC35AA5
#define KERNAL_CANARY_HIGH			0xF00F6996

//The running process's bank 0 where it really is (its NULL canary's first byte), set as it starts and put back when a
//process it ran ends: a process's bank 0 doesn't move while it runs.  And where the running stack's canary is in it:
//the bottom of a thread's stack, or of the program's main stack, which moves up as threads' stacks are made below it.
static uint32*		gpuiKernalCanaries = NULL;
static uint16		guiKernalStackCanary = KERNAL_USER_STACK_CANARY;

//The word in a program's bank 0 above its stack (USER_STACK_TOP) that is the running thread's distance from the linked
//thread_local data (UserStart.asm's __ThreadDelta, the compiler's CCPPTargetW65C816::HasThreadBlocks): written as a
//slot is switched to (KernalLoadCallState).
#define KERNAL_THREAD_DELTA_ADDRESS		0xF000

//A new thread's frame at the top of its stack (KernalThreadState): what RTI pulls (P, the PC and its bank), then the
//thread's entry and its argument, for HCP65/User's thread start.
#define KERNAL_THREAD_FRAME_SIZE	12


//////////////////////////////////////////////////////////////////////////
//
// Whether the running process's canaries are as the loader wrote them:
// KERNAL_PROCESS_NONE if they are, KERNAL_PROCESS_NULL_WRITE if the one at
// the bottom of its bank 0 isn't, else KERNAL_PROCESS_STACK_OVERFLOW if
// the one at the bottom of its stack (the running thread's) isn't.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalCheckCanaries(void)
{
	uint32*	puiBank;

	puiBank = gpuiKernalCanaries;
	if ((puiBank[0] != KERNAL_CANARY_LOW) || (puiBank[1] != KERNAL_CANARY_HIGH))
	{
		return KERNAL_PROCESS_NULL_WRITE;
	}
	puiBank = (uint32*)((uint8*)puiBank + guiKernalStackCanary);
	if ((puiBank[0] != KERNAL_CANARY_LOW) || (puiBank[1] != KERNAL_CANARY_HIGH))
	{
		return KERNAL_PROCESS_STACK_OVERFLOW;
	}
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// The physical low bank the running process's address is in, 0 if it
// isn't in one (or copies take kernal addresses).
//
//////////////////////////////////////////////////////////////////////////
static uint8 KernalUserLowBank(uint32 uiAddress)
{
	uint8	uiBank;

	if (gbKernalCopy)
	{
		return 0;
	}
	uiBank = KernalRemapPage(guiKernalProcess)[(uiAddress >> 16) & 0xFF];
	return (gauiKernalBanks[uiBank] == KERNAL_BANK_LOW) ? uiBank : 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The next run of a copy at the running process's uiAddress, which is in
// a low bank: no more than uiLength, the rest of the bank, or the
// bounce buffer.  0 if it isn't in a low bank or there is no copier.
//
//////////////////////////////////////////////////////////////////////////
static uint32 KernalLowRun(uint32 uiAddress, uint32 uiLength, uint8* puiLowBank)
{
	uint32	uiRun;

	*puiLowBank = KernalUserLowBank(uiAddress);
	if ((*puiLowBank == 0) || !KernalHasCopier())
	{
		return 0;
	}
	uiRun = 0x10000 - (uiAddress & 0xFFFF);
	uiRun = (uiRun < uiLength) ? uiRun : uiLength;
	return (uiRun < KERNAL_COPIER_BOUNCE_SIZE) ? uiRun : KERNAL_COPIER_BOUNCE_SIZE;
}


//////////////////////////////////////////////////////////////////////////
//
// For a caller that reads the running process's memory where it is
// (KernalUserPointer) when that gave NULL: the next run of uiLength bytes
// at uiAddress, in a low bank, moved to the bounce buffer, and how long
// the run is.  NULL if it isn't in a low bank (or the process hasn't it).
//
//////////////////////////////////////////////////////////////////////////
uint8* KernalUserLowToBounce(uint32 uiAddress, uint32 uiLength, uint32* puiRun)
{
	uint8	uiLowBank;

	*puiRun = KernalLowRun(uiAddress, uiLength, &uiLowBank);
	if ((*puiRun == 0) || !KernalCopierMove(uiLowBank, (uint16)uiAddress, 0, (uint16)*puiRun, false))
	{
		return NULL;
	}
	return KernalCopierBounce();
}


//////////////////////////////////////////////////////////////////////////
//
// For a driver that reads the running process's memory where it is
// (KernalUserPointer) and found it isn't there: uiLength bytes (up to
// KERNAL_USER_BOUNCE_SIZE) at uiAddress, in whichever of its banks, low
// or not, put one after another in the bounce buffer, which is main
// memory (a board's copies reach it).  NULL if the process hasn't them
// all, or there are no low banks (so no bounce buffer).
//
//////////////////////////////////////////////////////////////////////////
uint8* KernalUserToBounce(uint32 uiAddress, uint32 uiLength)
{
	uint8*	puiBounce;
	uint8*	puiSource;
	uint32	uiDone;
	uint32	uiRun;
	uint8	uiLowBank;

	puiBounce = KernalCopierBounce();
	if (!puiBounce || (uiLength > KERNAL_USER_BOUNCE_SIZE))
	{
		return NULL;
	}
	for (uiDone = 0; uiDone < uiLength; uiDone += uiRun)
	{
		puiSource = KernalUserPointer(uiAddress + uiDone, &uiRun);
		if (puiSource)
		{
			uiRun = (uiRun < uiLength - uiDone) ? uiRun : uiLength - uiDone;
			memcpy32(puiBounce + uiDone, puiSource, uiRun);
			continue;
		}
		uiRun = KernalLowRun(uiAddress + uiDone, uiLength - uiDone, &uiLowBank);
		if ((uiRun == 0) || !KernalCopierMove(uiLowBank, (uint16)(uiAddress + uiDone), (uint16)uiDone, (uint16)uiRun, false))
		{
			return NULL;
		}
	}
	return puiBounce;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the running process has the memory at uiAddress, in a low bank
// or not, and how many bytes from it are in the same bank.
//
//////////////////////////////////////////////////////////////////////////
bool KernalUserMapped(uint32 uiAddress, uint32* puiInBank)
{
	if (KernalUserPointer(uiAddress, puiInBank))
	{
		return true;
	}
	if (KernalUserLowBank(uiAddress) == 0)
	{
		return false;
	}
	*puiInBank = 0x10000 - (uiAddress & 0xFFFF);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Copies between kernal memory and the running process's.  False if the
// process hasn't all of the banks.  A low bank's part goes through the
// bounce buffer, which the copier moves to or from the bank.
//
//////////////////////////////////////////////////////////////////////////
bool KernalCopyToUser(uint32 uiAddress, const uint8* puiSource, uint32 uiLength)
{
	uint8*	puiDest;
	uint32	uiInBank;
	uint8	uiLowBank;

	while (uiLength > 0)
	{
		puiDest = KernalUserPointer(uiAddress, &uiInBank);
		if (!puiDest)
		{
			uiInBank = KernalLowRun(uiAddress, uiLength, &uiLowBank);
			if (uiInBank == 0)
			{
				return false;
			}
			memcpy32(KernalCopierBounce(), puiSource, uiInBank);
			if (!KernalCopierMove(uiLowBank, (uint16)uiAddress, 0, (uint16)uiInBank, true))
			{
				return false;
			}
			uiAddress += uiInBank;
			puiSource += uiInBank;
			uiLength -= uiInBank;
			continue;
		}
		uiInBank = (uiInBank < uiLength) ? uiInBank : uiLength;
		memcpy32(puiDest, puiSource, uiInBank);  //A bank's 65536 bytes is more than a size_t.
		uiAddress += uiInBank;
		puiSource += uiInBank;
		uiLength -= uiInBank;
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Reads uiLength bytes of pcFile into the running process's memory at
// uiAddress, straight into its banks (they are main memory, where the SD
// Card Board's DMA puts sectors), a bank's worth at a time.  A low bank's
// part is read into the bounce buffer, which the copier moves to it.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalReadToUser(CAbstractFile* pcFile, uint32 uiAddress, uint32 uiLength)
{
	uint8*	puiDest;
	uint32	uiInBank;
	uint8	uiLowBank;

	while (uiLength > 0)
	{
		puiDest = KernalUserPointer(uiAddress, &uiInBank);
		uiLowBank = 0;
		if (!puiDest)
		{
			uiInBank = KernalLowRun(uiAddress, uiLength, &uiLowBank);
			if (uiInBank == 0)
			{
				return KERNAL_PROCESS_NO_MEMORY;
			}
			puiDest = KernalCopierBounce();
		}
		uiInBank = (uiInBank < uiLength) ? uiInBank : uiLength;
		if (pcFile->Read(puiDest, uiInBank, 1) != 1)
		{
			return KERNAL_PROCESS_BAD_FILE;
		}
		if ((uiLowBank != 0) && !KernalCopierMove(uiLowBank, (uint16)uiAddress, 0, (uint16)uiInBank, true))
		{
			return KERNAL_PROCESS_NO_MEMORY;
		}
		uiAddress += uiInBank;
		uiLength -= uiInBank;
	}
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// KernalReadToUser from a file on the card.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalReadFatToUser(CFatFile* pcFile, uint32 uiAddress, uint32 uiLength)
{
	CFatAbstractFile	cFatAbstractFile;

	cFatAbstractFile.Init(pcFile);
	return KernalReadToUser(&cFatAbstractFile, uiAddress, uiLength);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool KernalCopyFromUser(uint8* puiDest, uint32 uiAddress, uint32 uiLength)
{
	uint8*	puiSource;
	uint32	uiInBank;
	uint8	uiLowBank;

	while (uiLength > 0)
	{
		puiSource = KernalUserPointer(uiAddress, &uiInBank);
		if (!puiSource)
		{
			uiInBank = KernalLowRun(uiAddress, uiLength, &uiLowBank);
			if ((uiInBank == 0) || !KernalCopierMove(uiLowBank, (uint16)uiAddress, 0, (uint16)uiInBank, false))
			{
				return false;
			}
			memcpy32(puiDest, KernalCopierBounce(), uiInBank);
			uiAddress += uiInBank;
			puiDest += uiInBank;
			uiLength -= uiInBank;
			continue;
		}
		uiInBank = (uiInBank < uiLength) ? uiInBank : uiLength;
		memcpy32(puiDest, puiSource, uiInBank);  //A bank's 65536 bytes is more than a size_t.
		uiAddress += uiInBank;
		puiDest += uiInBank;
		uiLength -= uiInBank;
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The running process's call arguments: the words on its stack from
// uiOffset.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalArgumentWord(uint16 uiOffset)
{
	return (uint16)(gpuiKernalArguments[uiOffset] | (gpuiKernalArguments[uiOffset + 1] << 8));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static uint32 KernalArgumentLong(uint16 uiOffset)
{
	return (uint32)KernalArgumentWord(uiOffset) | ((uint32)KernalArgumentWord((uint16)(uiOffset + 2)) << 16);
}


//////////////////////////////////////////////////////////////////////////
//
// A zero terminated string from the running process.  False if it is too
// long or not in its memory.
//
//////////////////////////////////////////////////////////////////////////
bool KernalUserString(uint32 uiAddress, char* szDest, uint16 uiMax)
{
	uint8*	puiChar;
	uint16	i;
	uint16	j;
	uint32	uiRun;
	uint8	uiLowBank;

	for (i = 0; i < uiMax; i++)
	{
		puiChar = KernalUserAddress(uiAddress + i);
		if (!puiChar)
		{
			//In a low bank: as much as there is room for, or to the bank's end, through the copier.
			uiRun = KernalLowRun(uiAddress + i, (uint32)(uiMax - i), &uiLowBank);
			if ((uiRun == 0) || !KernalCopierMove(uiLowBank, (uint16)(uiAddress + i), 0, (uint16)uiRun, false))
			{
				return false;
			}
			memcpy(&szDest[i], KernalCopierBounce(), (size_t)uiRun);
			for (j = 0; j < (uint16)uiRun; j++)
			{
				if (szDest[i + j] == '\0')
				{
					return true;
				}
			}
			i = (uint16)(i + uiRun - 1);
			continue;
		}
		szDest[i] = (char)*puiChar;
		if (szDest[i] == '\0')
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Gives the process's bank uiBank a physical bank (not cleared), if it
// hasn't one.  False if there are none left: the last free bank is never
// given, the kernal keeps it for its main memory heap.  The lowest free
// bank is given; with bLow, once there is none of those, a low bank
// (only the heap's banks may be).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static bool KernalMapBank(uint8 uiProcess, uint8 uiBank, bool bLow = false)
{
	uint8*	puiPage;
	uint16	uiPhysical;

	puiPage = KernalRemapPage(uiProcess);
	if (puiPage[uiBank] != 0)
	{
		return true;
	}
	if (!KernalFindFreeBank(&uiPhysical) || (guiKernalFreeBanks < 2))
	{
		if (!bLow || !KernalHasCopier() || !KernalFindFreeLowBank(&uiPhysical))
		{
			return false;
		}
	}
	KernalSetBankOwner(uiPhysical, uiProcess);
	puiPage[uiBank] = (uint8)uiPhysical;
	KernalDebugBank((uint8)uiPhysical);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the uiBanks banks from uiAddress's (the first byte of a bank)
// are all the running process's heap's: from its first heap bank (the
// loader's, after its code and data) to HCP65User.h's KERNAL_HEAP_END,
// but the maths tables', so a program can't map or unmap its own code.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static bool KernalIsHeapBanks(uint32 uiAddress, uint16 uiBanks)
{
	uint32	uiBank;
	uint32	uiLast;

	if ((uiBanks == 0) || ((uiAddress & (KERNAL_HEAP_BANK_SIZE - 1)) != 0) ||
		((uiAddress >> 16) < gauiKernalHeapBanks[guiKernalProcess - KERNAL_PROCESS_BASE_ID]))
	{
		return false;
	}
	uiBank = uiAddress >> 16;
	uiLast = uiBank + uiBanks - 1;
	if (uiLast >= (KERNAL_HEAP_END >> 16))
	{
		return false;
	}
	return (uiLast < KERNAL_TABLES_USER_BANK) || (uiBank >= KERNAL_TABLES_USER_BANK + KERNAL_NUM_TABLE_BANKS);
}


//////////////////////////////////////////////////////////////////////////
//
// The map banks call: the running process's uiBanks banks of its heap
// from uiAddress's, all or none (those it has already stay).
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalMapHeapBanks(uint32 uiAddress, uint16 uiBanks)
{
	uint8*	puiPage;
	uint16	uiProcessBanks;
	uint16	uiFreeBanks;
	uint16	uiNeeded;
	uint16	i;

	if (!KernalIsHeapBanks(uiAddress, uiBanks))
	{
		return KERNAL_PROCESS_BAD_ADDRESS;
	}
	puiPage = KernalRemapPage(guiKernalProcess);
	uiNeeded = 0;
	for (i = 0; i < uiBanks; i++)
	{
		if (puiPage[(uiAddress >> 16) + i] == 0)
		{
			uiNeeded++;
		}
		else if (gauiKernalBankOwners[puiPage[(uiAddress >> 16) + i]] != guiKernalProcess)
		{
			//A board's memory mapped there (KernalMapDeviceBanks), not heap.
			return KERNAL_PROCESS_BAD_ADDRESS;
		}
	}
	//The last free bank isn't given (KernalMapBank); low banks are once the others are used up.  A satellite asks MPU0
	//for what it lacks first (C9).
	KernalCountProcessBanks(&uiProcessBanks, &uiFreeBanks);
	if ((uiNeeded + 1 > uiFreeBanks) && gfKernalAskForBanks)
	{
		gfKernalAskForBanks((uint16)(uiNeeded + 1 - uiFreeBanks));
		KernalCountProcessBanks(&uiProcessBanks, &uiFreeBanks);
	}
	uiFreeBanks = (uiFreeBanks > 0) ? (uint16)(uiFreeBanks - 1) : 0;
	if (KernalHasCopier())
	{
		uiFreeBanks = (uint16)(uiFreeBanks + guiKernalFreeLowBanks);
	}
	if (uiNeeded > uiFreeBanks)
	{
		return KERNAL_PROCESS_NO_MEMORY;
	}
	for (i = 0; i < uiBanks; i++)
	{
		KernalMapBank(guiKernalProcess, (uint8)((uiAddress >> 16) + i), true);
	}
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// The unmap banks call: the running process's uiBanks banks of its heap
// from uiAddress's given back (those it has).
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalUnmapHeapBanks(uint32 uiAddress, uint16 uiBanks)
{
	if (!KernalIsHeapBanks(uiAddress, uiBanks))
	{
		return KERNAL_PROCESS_BAD_ADDRESS;
	}
	KernalGiveBackBanks(KernalRemapPage(guiKernalProcess), (uint16)(uiAddress >> 16), uiBanks, guiKernalProcess);
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the uiBanks banks from uiAddress's are the running process's
// heap's (KernalIsHeapBanks) and none of them is mapped.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalAreBanksUnmapped(const uint8* puiPage, uint32 uiAddress, uint16 uiBanks)
{
	uint16	i;

	if (!KernalIsHeapBanks(uiAddress, uiBanks))
	{
		return false;
	}
	for (i = 0; i < uiBanks; i++)
	{
		if (puiPage[(uiAddress >> 16) + i] != 0)
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Shared block uiShared's banks (KernalMemory.h) put in the remap page
// from uiBank, lowest physical bank first, and one more process counted
// as mapping it.
//
//////////////////////////////////////////////////////////////////////////
static void KernalPutShared(uint8* puiPage, uint8 uiBank, uint8 uiShared)
{
	uint16	uiPhysical;

	for (uiPhysical = 1; uiPhysical < KERNAL_NUM_BANKS; uiPhysical++)
	{
		if (gauiKernalBankOwners[uiPhysical] == uiShared)
		{
			puiPage[uiBank] = (uint8)uiPhysical;
			uiBank++;
		}
	}
	gauiKernalSharedMaps[uiShared - 1]++;
}


//////////////////////////////////////////////////////////////////////////
//
// The shared block whose first bank the remap page maps at uiBank taken
// out of it, and the block freed if no other process maps it.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalTakeShared(uint8* puiPage, uint8 uiBank, uint8 uiShared)
{
	memset(&puiPage[uiBank], 0, gauiKernalSharedBanks[uiShared - 1]);
	KernalDropShared(uiShared);
}


//////////////////////////////////////////////////////////////////////////
//
// One less process maps shared block uiShared (on MPU0, a satellite
// counting as one while any of its processes maps it, C11).  When none
// is left a satellite tells MPU0 (KernalLeaveShared), and MPU0 frees the
// block's banks.
//
//////////////////////////////////////////////////////////////////////////
void KernalDropShared(uint8 uiShared)
{
	uint16	uiPhysical;

	if ((uiShared == 0) || (uiShared > KERNAL_MAX_SHARED_BLOCKS) || (gauiKernalSharedMaps[uiShared - 1] == 0))
	{
		return;
	}
	gauiKernalSharedMaps[uiShared - 1]--;
	if (gauiKernalSharedMaps[uiShared - 1] != 0)
	{
		return;
	}
	if (KernalProcessorNumber() != 0)
	{
		KernalLeaveShared(uiShared);
		return;
	}
	KernalPublishShared(uiShared, 0);
	for (uiPhysical = 1; uiPhysical < KERNAL_NUM_BANKS; uiPhysical++)
	{
		if (gauiKernalBankOwners[uiPhysical] == uiShared)
		{
			KernalSetBankOwner(uiPhysical, 0);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The shared block the remap page maps at uiBank, 0 if it maps none
// there.
//
//////////////////////////////////////////////////////////////////////////
static uint8 KernalSharedAt(const uint8* puiPage, uint8 uiBank)
{
	uint8	uiOwner;

	uiOwner = gauiKernalBankOwners[puiPage[uiBank]];
	return ((uiOwner != 0) && (uiOwner <= KERNAL_MAX_SHARED_BLOCKS)) ? uiOwner : 0;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: a new shared block of uiBanks banks of main memory, cleared, that
// nothing maps yet, published for the satellites (C11).  Its ID in
// *puiShared.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalMakeShared(uint16 uiBanks, uint8* puiShared)
{
	uint8*	puiBank;
	uint16	uiPhysical;
	uint8	uiShared;
	uint16	i;

	uiShared = 1;
	while (gauiKernalSharedMaps[uiShared - 1] != 0)
	{
		if (uiShared == KERNAL_MAX_SHARED_BLOCKS)
		{
			return KERNAL_PROCESS_NO_MEMORY;
		}
		uiShared++;
	}

	//The last free bank isn't given (KernalMapBank).  Shared banks are never low banks: kernel mode reaches them.
	if (guiKernalFreeBanks <= uiBanks)
	{
		return KERNAL_PROCESS_NO_MEMORY;
	}
	for (i = 0; i < uiBanks; i++)
	{
		KernalFindFreeBank(&uiPhysical);
		KernalSetBankOwner(uiPhysical, uiShared);
		KernalDebugBank((uint8)uiPhysical);
		puiBank = (uint8*)((uint32)uiPhysical << 16);
		memset(puiBank, 0, 0x8000);
		memset(puiBank + 0x8000, 0, 0x8000);
	}
	gauiKernalSharedBanks[uiShared - 1] = (uint8)uiBanks;
	KernalPublishShared(uiShared, (uint8)uiBanks);
	*puiShared = uiShared;
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, for a satellite (C11): a new shared block of uiData banks if
// bMake, or shared block uiData, which the satellite maps, counted once
// for it; the block in *puiShared.  A KERNAL_PROCESS_* result.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalSatelliteShared(bool bMake, uint8 uiData, uint8* puiShared)
{
	uint16	uiResult;

	if (bMake)
	{
		uiResult = KernalMakeShared(uiData, puiShared);
	}
	else
	{
		*puiShared = uiData;
		uiResult = ((uiData != 0) && (uiData <= KERNAL_MAX_SHARED_BLOCKS) && (gauiKernalSharedMaps[uiData - 1] != 0)) ? KERNAL_PROCESS_NONE : KERNAL_PROCESS_NOT_FOUND;
	}
	if (uiResult == KERNAL_PROCESS_NONE)
	{
		gauiKernalSharedMaps[*puiShared - 1]++;
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The share banks call: a new shared block of uiBanks banks of main
// memory, cleared, mapped into the running process at uiAddress's bank,
// which must be unmapped heap banks.  Its ID in *puiShared.  A satellite
// has MPU0 make it (C11).
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalShareBanks(uint32 uiAddress, uint16 uiBanks, uint8* puiShared)
{
	uint8*	puiPage;
	uint8	uiShared;
	uint16	uiResult;

	puiPage = KernalRemapPage(guiKernalProcess);
	if (!KernalAreBanksUnmapped(puiPage, uiAddress, uiBanks))
	{
		return KERNAL_PROCESS_BAD_ADDRESS;
	}
	uiShared = 0;
	if (KernalProcessorNumber() != 0)
	{
		uiResult = (uiBanks < 256) ? KernalAskShared(KERNAL_MESSAGE_SHARE, (uint8)uiBanks, &uiShared) : KERNAL_PROCESS_NO_MEMORY;
	}
	else
	{
		uiResult = KernalMakeShared(uiBanks, &uiShared);
	}
	if (uiResult != KERNAL_PROCESS_NONE)
	{
		return uiResult;
	}
	KernalPutShared(puiPage, (uint8)(uiAddress >> 16), uiShared);
	*puiShared = uiShared;
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// The map shared call: shared block uiShared mapped into the running
// process at uiAddress's bank, which must be unmapped heap banks.
// KERNAL_PROCESS_NOT_FOUND if there is no such block, and
// KERNAL_PROCESS_BAD_ADDRESS if the process maps it already.  A block is
// MPU0's: a satellite whose processes don't map it yet asks MPU0 (C11).
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalMapShared(uint8 uiShared, uint32 uiAddress)
{
	uint8*	puiPage;
	uint16	uiBank;
	uint16	uiResult;
	bool	bAsked;

	if ((uiShared == 0) || (uiShared > KERNAL_MAX_SHARED_BLOCKS))
	{
		return KERNAL_PROCESS_NOT_FOUND;
	}

	//Asked first: the block's size is MPU0's once it counts this processor, so it can't change meanwhile.
	bAsked = (KernalProcessorNumber() != 0) && (gauiKernalSharedMaps[uiShared - 1] == 0);
	if (bAsked)
	{
		uiResult = KernalAskShared(KERNAL_MESSAGE_MAP_SHARED, uiShared, &uiShared);
		if (uiResult != KERNAL_PROCESS_NONE)
		{
			return uiResult;
		}
	}
	else if (gauiKernalSharedMaps[uiShared - 1] == 0)
	{
		return KERNAL_PROCESS_NOT_FOUND;
	}
	puiPage = KernalRemapPage(guiKernalProcess);
	for (uiBank = 0; uiBank < KERNAL_NUM_BANKS; uiBank++)
	{
		if (KernalSharedAt(puiPage, (uint8)uiBank) == uiShared)
		{
			return KERNAL_PROCESS_BAD_ADDRESS;
		}
	}
	if (!KernalAreBanksUnmapped(puiPage, uiAddress, gauiKernalSharedBanks[uiShared - 1]))
	{
		if (bAsked)
		{
			KernalLeaveShared(uiShared);
		}
		return KERNAL_PROCESS_BAD_ADDRESS;
	}
	KernalPutShared(puiPage, (uint8)(uiAddress >> 16), uiShared);
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// The unmap shared call: the shared block the running process maps from
// uiAddress (its first byte) taken out, and freed if no other process
// maps it.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalUnmapShared(uint32 uiAddress)
{
	uint8*	puiPage;
	uint8	uiBank;
	uint8	uiShared;

	puiPage = KernalRemapPage(guiKernalProcess);
	uiBank = (uint8)(uiAddress >> 16);
	uiShared = KernalSharedAt(puiPage, uiBank);
	if ((uiShared == 0) || ((uiAddress & 0xFF00FFFF) != 0) || ((uiBank != 0) && (KernalSharedAt(puiPage, (uint8)(uiBank - 1)) == uiShared)))
	{
		return KERNAL_PROCESS_BAD_ADDRESS;
	}
	KernalTakeShared(puiPage, uiBank, uiShared);
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// A board's memory mapped into process uiProcess: its uiBanks physical
// banks from uiPhysical (a window's, which no process owns) at the
// highest uiBanks of the process's heap banks that it hasn't mapped, so
// it reads and writes them in place (the Coprocessor Board's driver's).
// The process address in *puiAddress; KERNAL_PROCESS_NO_MEMORY if there
// is no such room.  Its heap can't grow into them (KernalMapHeapBanks),
// and KernalUnmapDeviceBanks or the process's end takes them out.
// uiProcess is a unit's owner (KernalCallerOwner): for another
// processor's process that processor does it (KernalAskDeviceBanks).
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalMapDeviceBanks(uint8 uiProcess, uint8 uiPhysical, uint16 uiBanks, uint32* puiAddress)
{
	uint8*	puiPage;
	uint16	uiFirst;
	uint16	uiBank;
	uint16	uiFree;
	uint16	i;

	if (KernalIsRemoteOwner(uiProcess))
	{
		*puiAddress = 0;
		return KernalAskDeviceBanks(KERNAL_MESSAGE_MAP_BANKS, uiProcess, uiPhysical, uiBanks, puiAddress);
	}
	if (!KernalIsProcessID(uiProcess) || (uiPhysical == 0) || (uiBanks == 0) || ((uint16)uiPhysical + uiBanks > KERNAL_NUM_BANKS))
	{
		return KERNAL_PROCESS_BAD_ADDRESS;
	}
	puiPage = KernalRemapPage(uiProcess);
	uiFirst = gauiKernalHeapBanks[uiProcess - KERNAL_PROCESS_BASE_ID];

	//Down from the maths tables, the first run of uiBanks unmapped banks.
	uiFree = 0;
	for (uiBank = KERNAL_TABLES_USER_BANK; uiBank > uiFirst; uiBank--)
	{
		if (puiPage[uiBank - 1] != 0)
		{
			uiFree = 0;
			continue;
		}
		uiFree++;
		if (uiFree == uiBanks)
		{
			for (i = 0; i < uiBanks; i++)
			{
				puiPage[uiBank - 1 + i] = (uint8)(uiPhysical + i);
			}
			*puiAddress = (uint32)(uiBank - 1) << 16;
			return KERNAL_PROCESS_NONE;
		}
	}
	return KERNAL_PROCESS_NO_MEMORY;
}


//////////////////////////////////////////////////////////////////////////
//
// The board's banks KernalMapDeviceBanks mapped at uiAddress taken out
// of process uiProcess's page (KernalMapDeviceBanks'): only those still
// mapped to them, so it does nothing once the process has ended.
//
//////////////////////////////////////////////////////////////////////////
void KernalUnmapDeviceBanks(uint8 uiProcess, uint32 uiAddress, uint8 uiPhysical, uint16 uiBanks)
{
	uint8*	puiPage;
	uint16	uiBank;
	uint16	i;

	if (KernalIsRemoteOwner(uiProcess))
	{
		KernalAskDeviceBanks(KERNAL_MESSAGE_UNMAP_BANKS, uiProcess, uiPhysical, uiBanks, &uiAddress);
		return;
	}
	if (!KernalIsProcessID(uiProcess))
	{
		return;
	}
	puiPage = KernalRemapPage(uiProcess);
	uiBank = (uint16)(uiAddress >> 16);
	for (i = 0; (i < uiBanks) && (uiBank + i < KERNAL_NUM_BANKS); i++)
	{
		if (puiPage[uiBank + i] == (uint8)(uiPhysical + i))
		{
			puiPage[uiBank + i] = 0;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The banks of main memory processes can have, and how many of them no
// process has.
//
//////////////////////////////////////////////////////////////////////////
void KernalCountProcessBanks(uint16* puiProcessBanks, uint16* puiFreeBanks)
{
	*puiProcessBanks = guiKernalProcessBanks;
	*puiFreeBanks = guiKernalFreeBanks;
}


//////////////////////////////////////////////////////////////////////////
//
// Takes the process's banks back and clears its page of the remap table;
// the shared blocks it maps are unmapped (KernalUnmapShared).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalFreeProcess(uint8 uiProcess)
{
	uint8*	puiPage;
	uint16	uiPhysical;
	uint16	uiBank;
	uint8	uiShared;

	//A block's first bank takes the whole block out of the page.
	puiPage = KernalRemapPage(uiProcess);
	for (uiBank = 0; uiBank < KERNAL_NUM_BANKS; uiBank++)
	{
		uiShared = KernalSharedAt(puiPage, (uint8)uiBank);
		if (uiShared != 0)
		{
			KernalTakeShared(puiPage, (uint8)uiBank, uiShared);
		}
	}
	for (uiPhysical = 0; uiPhysical < KERNAL_NUM_BANKS; uiPhysical++)
	{
		if (gauiKernalBankOwners[uiPhysical] == uiProcess)
		{
			KernalSetBankOwner(uiPhysical, 0);
		}
	}
	memset(KernalRemapPage(uiProcess), 0, 256);
}


//////////////////////////////////////////////////////////////////////////
//
// Maps the banks uiAddress to uiAddress + uiSize - 1 are in.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalMapRange(uint8 uiProcess, uint32 uiAddress, uint32 uiSize)
{
	uint32	uiBank;

	if (uiSize == 0)
	{
		return true;
	}
	for (uiBank = uiAddress >> 16; uiBank <= ((uiAddress + uiSize - 1) >> 16); uiBank++)
	{
		if (!KernalMapBank(uiProcess, (uint8)uiBank))
		{
			return false;
		}
	}
	return true;
}


static uint16 KernalLoadExecutableObject(CAsm65Object* pcObject, CAbstractFile* pcFile, uint8 uiProcess, bool bLoaded);
static uint16 KernalReadPlacedBytes(CFatFile* pcFile, uint32 uiPosition, uint8* puiDest, uint32 uiLength);
static void KernalClearPlaced(uint8* puiDest, uint32 uiLength);


//////////////////////////////////////////////////////////////////////////
//
// Whether uiSize bytes from uiAt are where a process's own code and data
// may go: from bank 1 up to the maths tables (KERNAL_HEAP_END, $FB0000;
// bank 0 is its direct page and stack).  Its heap goes after them, so a
// section can't be in it.  The linker's -limit should catch a program
// that grew too big; this stops one that wasn't linked with it from being
// loaded over the tables or its own bank $FF.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalIsProcessSection(uint32 uiAt, uint32 uiSize)
{
	if (uiSize == 0)
	{
		return true;
	}
	if ((uiAt >= KERNAL_HEAP_END) || (uiSize > KERNAL_HEAP_END - uiAt))
	{
		return false;
	}
	return (uiAt >> 16) != 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Reads an executable from the volume into a new process's banks: a
// CAsm65Object whose sections are all placed (at an address in the
// process's own banks), with a UserStart symbol and optionally a
// UserHeapSize: the heap the program needs at once, mapped from the
// heap's start before it starts; Libc65 maps the rest of its heap as it
// needs it (HCP65User.h's SKernalHeapInfo, which the loader writes at
// $FF0300).  The heap starts at the first bank after the highest section,
// or at $200000 (KERNAL_HEAP_LOWEST_START) if that is higher.  Every
// section must be where the process's code and data may go
// (KernalIsProcessSection), or nothing is mapped and it is
// KERNAL_PROCESS_BAD_ADDRESS; a UserHeapSize that doesn't fit between the
// program and the tables is KERNAL_PROCESS_NO_MEMORY.  Puts the interrupt
// frame RTI starts it with on its stack.  A seldom entry (Kernal.h).
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE uint16 KernalLoadExecutable(const char* szPath, uint8 uiProcess, const uint8* puiBytes, uint32 uiSize)
{
	CFatFile			cFile;
	EFatCode			eResult;
	CFatAbstractFile	cFatAbstractFile;
	CKernalBytesFile	cBytesFile;
	CAbstractFile*		pcFile;
	CAsm65Object		cObject;
	CChunkFile			cChunkFile;
	bool				bLoaded;
	uint16				uiResult;

	//A satellite's from the bytes MPU0 read into main memory (C10), MPU0's from the card.
	if (puiBytes)
	{
		cBytesFile.Init(puiBytes, uiSize);
		pcFile = &cBytesFile;
	}
	else
	{
		//A satellite has no card: its programs come from MPU0 (KernalProcessors.h).
		if (KernalProcessorNumber() != 0)
		{
			return KERNAL_PROCESS_NOT_FOUND;
		}
		eResult = KernalOpenPath(&cFile, szPath, FAT_FILE_ACCESS_READ);
		if (eResult != FAT_SUCCESS)
		{
			return KernalOpenResult(eResult, KERNAL_PROCESS_NOT_FOUND);
		}
		cFatAbstractFile.Init(&cFile);
		pcFile = &cFatAbstractFile;
	}

	//Read straight from the volume (chunk files without hashes don't link MD5, which the kernal hasn't).  The sections' bytes are
	//left in the file and read into the process's banks once they are mapped: an executable can be bigger than the
	//kernal's heap.
	cObject.Init("");
	cObject.SetSkipSectionBytes(true);
	cChunkFile.Init(pcFile);
	bLoaded = cChunkFile.ReadOpen();
	bLoaded = bLoaded && cObject.ReadChunks(&cChunkFile);
	uiResult = KernalLoadExecutableObject(&cObject, pcFile, uiProcess, bLoaded);
	cChunkFile.ReadClose();		//Frees what a read that failed allocated too.
	cChunkFile.Kill();
	cObject.Kill();
	if (!puiBytes)
	{
		cFile.Close();
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// A placed object's sections (an executable's or a coprocessor
// program's, CAsm65Object with every section placed) read from the
// volume into kernal memory at puiBase: each section's bytes at puiBase
// plus its address, then zeros to its size (so bss is cleared).  Every
// section must end at or below uiLimit, or nothing is written and it is
// KERNAL_PROCESS_BAD_ADDRESS.  KERNAL_PROCESS_NOT_FOUND if there is no
// such file, KERNAL_PROCESS_BAD_FILE if it isn't one or can't be read.
// The Coprocessor Board's driver loads a coprocessor's memory with it,
// inside a device call: the reading is done on the file stack
// (KernalOnFileStack), not the process's.
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE uint16 KernalLoadPlacedHere(const char* szPath, uint8* puiBase, uint32 uiLimit);
static const char*	gszKernalPlacedPath;	//KernalLoadPlacedObject's, for KernalLoadPlacedJob.
static uint8*		gpuiKernalPlacedBase;
static uint32		guiKernalPlacedLimit;
static uint16		guiKernalPlacedResult;


static void KernalLoadPlacedJob(void)
{
	guiKernalPlacedResult = KernalLoadPlacedHere(gszKernalPlacedPath, gpuiKernalPlacedBase, guiKernalPlacedLimit);
}


uint16 KernalLoadPlacedObject(const char* szPath, uint8* puiBase, uint32 uiLimit)
{
	gszKernalPlacedPath = szPath;
	gpuiKernalPlacedBase = puiBase;
	guiKernalPlacedLimit = uiLimit;
	KernalOnFileStack(KernalLoadPlacedJob);
	return guiKernalPlacedResult;
}


//////////////////////////////////////////////////////////////////////////
//
// KernalLoadPlacedObject's work, on the stack it is called on.  A seldom
// entry (Kernal.h).
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE uint16 KernalLoadPlacedHere(const char* szPath, uint8* puiBase, uint32 uiLimit)
{
	CFatFile			cFile;
	EFatCode			eResult;
	CFatAbstractFile	cFatAbstractFile;
	CAsm65Object		cObject;
	CChunkFile			cChunkFile;
	SAsm65Section*		psSection;
	uint16				uiResult;
	size				i;

	eResult = KernalOpenPath(&cFile, szPath, FAT_FILE_ACCESS_READ);
	if (eResult != FAT_SUCCESS)
	{
		return KernalOpenResult(eResult, KERNAL_PROCESS_NOT_FOUND);
	}
	cFatAbstractFile.Init(&cFile);
	cObject.Init("");
	cObject.SetSkipSectionBytes(true);
	cChunkFile.Init(&cFatAbstractFile);
	uiResult = (cChunkFile.ReadOpen() && cObject.ReadChunks(&cChunkFile)) ? KERNAL_PROCESS_NONE : KERNAL_PROCESS_BAD_FILE;
	for (i = 0; (i < cObject.NumSections()) && (uiResult == KERNAL_PROCESS_NONE); i++)
	{
		psSection = cObject.GetSection(i);
		if (!psSection->bAt || (psSection->uiNumBytes > psSection->uiSize))
		{
			uiResult = KERNAL_PROCESS_BAD_FILE;
		}
		else if ((psSection->uiAt > uiLimit) || (psSection->uiSize > uiLimit - psSection->uiAt))
		{
			uiResult = KERNAL_PROCESS_BAD_ADDRESS;
		}
	}
	for (i = 0; (i < cObject.NumSections()) && (uiResult == KERNAL_PROCESS_NONE); i++)
	{
		psSection = cObject.GetSection(i);
		if (psSection->uiNumBytes > 0)
		{
			uiResult = KernalReadPlacedBytes(&cFile, (uint32)psSection->iBytesPosition, puiBase + psSection->uiAt, psSection->uiNumBytes);
		}
		if (psSection->uiSize > psSection->uiNumBytes)
		{
			KernalClearPlaced(puiBase + psSection->uiAt + psSection->uiNumBytes, psSection->uiSize - psSection->uiNumBytes);
		}
	}
	cChunkFile.ReadClose();		//Frees what a read that failed allocated too.
	cChunkFile.Kill();
	cObject.Kill();
	cFile.Close();
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes cleared at puiDest, in pieces memset can take (size_t
// is 16 bits on the W65C816).
//
//////////////////////////////////////////////////////////////////////////
static void KernalClearPlaced(uint8* puiDest, uint32 uiLength)
{
	uint16	uiPiece;

	while (uiLength > 0)
	{
		uiPiece = (uiLength < 0x8000) ? (uint16)uiLength : 0x8000;
		memset(puiDest, 0, uiPiece);
		puiDest += uiPiece;
		uiLength -= uiPiece;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes from the file at iPosition into kernal memory at
// puiDest, a bank at a time.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalReadPlacedBytes(CFatFile* pcFile, uint32 uiPosition, uint8* puiDest, uint32 uiLength)
{
	uint32	uiInBank;
	lsize	uiRead;

	if (pcFile->Seek(uiPosition, FAT_SEEK_START) != FAT_SUCCESS)
	{
		return KERNAL_PROCESS_BAD_FILE;
	}
	while (uiLength > 0)
	{
		uiInBank = 0x10000 - ((uint32)(size)puiDest & 0xFFFF);
		uiInBank = (uiInBank < uiLength) ? uiInBank : uiLength;
		if ((pcFile->Read(puiDest, uiInBank, &uiRead) != FAT_SUCCESS) || (uiRead != uiInBank))
		{
			return KERNAL_PROCESS_BAD_FILE;
		}
		puiDest += uiInBank;
		uiLength -= uiInBank;
	}
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// KernalLoadExecutable once the object is read (bLoaded): maps the
// process's banks and reads the sections' bytes from the file into them.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalLoadExecutableObject(CAsm65Object* pcObject, CAbstractFile* pcFile, uint8 uiProcess, bool bLoaded)
{
	SAsm65Section*		psSection;
	SAsm65ObjectSymbol*	psSymbol;
	SKernalHeapInfo*	psHeap;
	uint8*				puiPage;
	uint8*				puiStack;
	uint32				uiEntry;
	uint32				uiMemorySize;
	uint32				uiHeapStart;
	uint32				uiEnd;
	int32				iSymbol;
	size				i;

	if (!bLoaded)
	{
		return KERNAL_PROCESS_BAD_FILE;
	}
	iSymbol = pcObject->FindSymbol(KERNAL_PROCESS_ENTRY_SYMBOL);
	if (iSymbol < 0)
	{
		return KERNAL_PROCESS_NO_ENTRY;
	}
	psSymbol = pcObject->GetSymbol((size)iSymbol);
	uiEntry = (uint32)psSymbol->iValue;

	//Every section must be placed, and where the process's code and data may go, before anything is mapped.  The heap
	//starts at the bank after the highest one's end, or at KERNAL_HEAP_LOWEST_START.
	uiHeapStart = KERNAL_HEAP_LOWEST_START;
	for (i = 0; i < pcObject->NumSections(); i++)
	{
		psSection = pcObject->GetSection(i);
		if (!psSection->bAt)
		{
			return KERNAL_PROCESS_BAD_FILE;
		}
		if (!KernalIsProcessSection(psSection->uiAt, psSection->uiSize))
		{
			return KERNAL_PROCESS_BAD_ADDRESS;
		}
		uiEnd = (psSection->uiAt + psSection->uiSize + KERNAL_HEAP_BANK_SIZE - 1) & ~(uint32)(KERNAL_HEAP_BANK_SIZE - 1);
		if ((psSection->uiSize != 0) && (uiEnd > uiHeapStart))
		{
			uiHeapStart = uiEnd;
		}
	}
	gauiKernalHeapBanks[uiProcess - KERNAL_PROCESS_BASE_ID] = (uint8)(uiHeapStart >> 16);

	//UserHeapSize must fit between the program and the tables, as main memory must hold it (KernalMapRange).
	uiMemorySize = 0;
	iSymbol = pcObject->FindSymbol(KERNAL_PROCESS_HEAP_SYMBOL);
	if (iSymbol >= 0)
	{
		uiMemorySize = (uint32)pcObject->GetSymbol((size)iSymbol)->iValue;
		if (uiMemorySize > KERNAL_HEAP_END - uiHeapStart)
		{
			return KERNAL_PROCESS_NO_MEMORY;
		}
		if (uiMemorySize != 0)
		{
			uiMemorySize += uiHeapStart;
		}
	}

	//The process's page in the remap table: the banks every process has, its heap, the tables at their own address,
	//then the sections.
	puiPage = KernalRemapPage(uiProcess);
	for (i = 0; i < KERNAL_NUM_TABLE_BANKS; i++)
	{
		puiPage[KERNAL_TABLES_USER_BANK + i] = gauiKernalTableBanks[i];
	}
	bLoaded = true;
	for (i = 0; i < sizeof(gauiKernalProcessBanks); i++)
	{
		bLoaded &= KernalMapBank(uiProcess, gauiKernalProcessBanks[i]);
	}
	if (uiMemorySize > uiHeapStart)
	{
		bLoaded &= KernalMapRange(uiProcess, uiHeapStart, uiMemorySize - uiHeapStart);
	}
	for (i = 0; (i < pcObject->NumSections()) && bLoaded; i++)
	{
		psSection = pcObject->GetSection(i);
		if (!psSection->bAt)
		{
			return KERNAL_PROCESS_BAD_FILE;
		}
		bLoaded = KernalMapRange(uiProcess, psSection->uiAt, psSection->uiSize);
	}
	if (!bLoaded)
	{
		return KERNAL_PROCESS_NO_MEMORY;
	}

	//The sections' bytes, from the file straight into the process's banks.
	for (i = 0; (i < pcObject->NumSections()) && bLoaded; i++)
	{
		psSection = pcObject->GetSection(i);
		if (psSection->uiNumBytes > 0)
		{
			bLoaded = pcFile->Seek(psSection->iBytesPosition, EFSO_SET) &&
					  (KernalReadToUser(pcFile, psSection->uiAt, psSection->uiNumBytes) == KERNAL_PROCESS_NONE);
		}
	}
	if (!bLoaded)
	{
		return KERNAL_PROCESS_BAD_FILE;
	}

	//Where Libc65's heap is, and that it can map more of it (HCP65User.h).
	psHeap = (SKernalHeapInfo*)KernalUserAddress(KERNAL_HEAP_INFO_ADDRESS);
	psHeap->uiMemorySize = uiMemorySize;
	psHeap->uiMarker = KERNAL_HEAP_MARKER;
	psHeap->uiHeapStart = uiHeapStart;
	psHeap->uiHeapEnd = KERNAL_HEAP_END;

	//The kernal's vectors in the process's bank 0 too.  An interrupt's vector pull is what puts the board in kernel
	//mode, and the rest of the processor board sees that from the cycle after the first one of it: the first vector
	//byte comes from the process's bank 0 (HCP65Lib/Docs/hcp65/memory-map.md).  A program that overwrites them breaks
	//only itself.
	if (!KernalCopyToUser(KERNAL_VECTORS, (const uint8*)KERNAL_VECTORS, KERNAL_VECTORS_SIZE) ||
		!KernalCopyToUser(KERNAL_USER_NULL_CANARY, gauiKernalCanary, KERNAL_CANARY_SIZE) ||
		!KernalCopyToUser(KERNAL_USER_STACK_CANARY, gauiKernalCanary, KERNAL_CANARY_SIZE))
	{
		return KERNAL_PROCESS_NO_MEMORY;
	}

	//The interrupt frame RTI pulls from the process's stack: P, the entry's PC and its bank.
	puiStack = KernalUserAddress(KERNAL_USER_STACK_TOP - 3);
	puiStack[0] = KERNAL_PROCESS_STATUS;
	puiStack[1] = (uint8)uiEntry;
	puiStack[2] = (uint8)(uiEntry >> 8);
	puiStack[3] = (uint8)(uiEntry >> 16);
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// Loads an executable (see KernalLoadExecutable) as process uiProcess,
// with its path, its command line in its memory (SKernalCommandLine, its
// arguments shorter than KERNAL_COMMAND_LINE_SIZE: KernalCreateProcessFrom
// checks) and the state its first call starts from:
// the part of KernalCreateProcess (KernalScheduler.cpp) that is the
// process's memory.  From puiBytes (uiSize of them) if they are given (a
// satellite's program, C10), else from szPath on the card.  The emulator
// is told of it starting.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalLoadProcess(const char* szPath, const uint8* puiBytes, uint32 uiSize, const char* szArguments, uint8 uiProcess, SKernalCallState* psState)
{
	uint8				uiCaller;
	uint16				uiResult;
	SKernalCommandLine*	psCommandLine;

	//The process's memory is read and written through guiKernalProcess's remap page.
	uiCaller = guiKernalProcess;
	guiKernalProcess = uiProcess;
	KernalFreeProcess(uiProcess);
	uiResult = KernalLoadExecutable(szPath, uiProcess, puiBytes, uiSize);
	if (uiResult != KERNAL_PROCESS_NONE)
	{
		KernalFreeProcess(uiProcess);
		guiKernalProcess = uiCaller;
		return uiResult;
	}

	memset(psState, 0, sizeof(SKernalCallState));
	psState->sCall.uiUserS = KERNAL_USER_STACK_TOP - 4;
	psState->puiCanaries = (uint32*)KernalUserAddress(KERNAL_USER_NULL_CANARY);
	psState->uiStackCanary = KERNAL_USER_STACK_CANARY;
	psCommandLine = (SKernalCommandLine*)KernalUserAddress(KERNAL_COMMAND_LINE_ADDRESS);
	strncpy(psCommandLine->szPath, szPath, KERNAL_PROGRAM_PATH_LENGTH - 1);
	psCommandLine->szPath[KERNAL_PROGRAM_PATH_LENGTH - 1] = '\0';
	strncpy(psCommandLine->szArguments, szArguments, KERNAL_COMMAND_LINE_SIZE - 1);
	psCommandLine->szArguments[KERNAL_COMMAND_LINE_SIZE - 1] = '\0';
	strncpy(gaszKernalProcessPaths[uiProcess - KERNAL_PROCESS_BASE_ID], szPath, KERNAL_MAX_PATH - 1);
	gaszKernalProcessPaths[uiProcess - KERNAL_PROCESS_BASE_ID][KERNAL_MAX_PATH - 1] = '\0';
	KernalDebugProcessStarted(uiProcess, szPath);
	guiKernalProcess = uiCaller;
	return KERNAL_PROCESS_NONE;
}


static uint8	guiKernalFreeingProcess;	//KernalFreeProcessResources's process, for its jobs on the file stack,
static uint16	guiKernalFreeingCaller;		//and whose files to close (KernalCallerID).


//////////////////////////////////////////////////////////////////////////
//
// KernalFreeProcessResources's jobs on the file stack.
//
//////////////////////////////////////////////////////////////////////////
static void KernalCloseFilesJob(void)
{
	KernalCloseFiles(guiKernalFreeingCaller);
}


static void KernalFreeBanksJob(void)
{
	KernalFreeProcess(guiKernalFreeingProcess);
}


//////////////////////////////////////////////////////////////////////////
//
// The running process uiProcess has ended with uiExitCode: the emulator
// is told, and its screen, handles, files, boards and banks are given
// back, its handles on other processors' boards too (C6).  Closing a board can sleep (the UART Board's sends what is
// queued); closing its files and freeing its banks don't, and go on the
// file stack (KernalOnFileStack).
//
//////////////////////////////////////////////////////////////////////////
void KernalFreeProcessResources(uint8 uiProcess, uint16 uiExitCode)
{
	KernalDebugProcessEnded(uiProcess, uiExitCode);
	gcKernalScreen.ProcessEnded(uiProcess);
	KernalCloseHandles(uiProcess);
	KernalTellProcessEnded(uiProcess);
	guiKernalFreeingProcess = uiProcess;
	guiKernalFreeingCaller = (uint16)(((uint16)KernalProcessorNumber() << KERNAL_DEVICE_PROCESSOR_SHIFT) | uiProcess);
	KernalOnFileStack(KernalCloseFilesJob);
	KernalCloseDrivers(uiProcess);
	KernalOnFileStack(KernalFreeBanksJob);
}


//////////////////////////////////////////////////////////////////////////
//
// Another processor's process (uiCaller, KernalCallerID) has ended: the
// files and the boards' handles it had here are given back (C6).
//
//////////////////////////////////////////////////////////////////////////
void KernalFreeCallerResources(uint16 uiCaller)
{
	guiKernalFreeingCaller = uiCaller;
	KernalOnFileStack(KernalCloseFilesJob);
	KernalCloseCallerHandles(uiCaller);
}


//////////////////////////////////////////////////////////////////////////
//
// The running call's state, kept while another process runs.
//
//////////////////////////////////////////////////////////////////////////
void KernalSaveCallState(SKernalCallState* psState)
{
	memcpy(&psState->sCall, &gsKernalCall, sizeof(SKernalCall));
	psState->puiArguments = gpuiKernalArguments;
	psState->puiCanaries = gpuiKernalCanaries;
	psState->uiStackCanary = guiKernalStackCanary;
	psState->bKernalCopy = gbKernalCopy;
}


//////////////////////////////////////////////////////////////////////////
//
// Puts back uiProcess's call state (KernalSaveCallState's) as it is
// switched to, and the process ID register for its way back to user mode.
//
//////////////////////////////////////////////////////////////////////////
void KernalLoadCallState(const SKernalCallState* psState, uint8 uiProcess)
{
	memcpy(&gsKernalCall, &psState->sCall, sizeof(SKernalCall));
	gpuiKernalArguments = psState->puiArguments;
	gpuiKernalCanaries = psState->puiCanaries;
	guiKernalStackCanary = psState->uiStackCanary;
	gbKernalCopy = psState->bKernalCopy;
	guiKernalProcess = uiProcess;
	if (uiProcess != 0)
	{
		KernalWriteRegister(8, uiProcess);
	}
	if (gpuiKernalCanaries)
	{
		*(int32*)((uint8*)gpuiKernalCanaries + KERNAL_THREAD_DELTA_ADDRESS) = psState->iThreadDelta;
		KernalDebugStack(uiProcess, guiKernalStackCanary);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The four bytes of uiValue at puiDest, low first.
//
//////////////////////////////////////////////////////////////////////////
static void KernalPutLong(uint8* puiDest, uint32 uiValue)
{
	puiDest[0] = (uint8)uiValue;
	puiDest[1] = (uint8)(uiValue >> 8);
	puiDest[2] = (uint8)(uiValue >> 16);
	puiDest[3] = (uint8)(uiValue >> 24);
}


//////////////////////////////////////////////////////////////////////////
//
// A new thread's first state, its stack in the running program's bank 0
// from uiTop down to uiBottom: the canary at uiBottom, and at uiTop
// KERNAL_THREAD_FRAME_SIZE bytes, the frame KernalEnterUser's RTI pulls
// (P, then uiStart, HCP65/User's thread start, which pulls uiEntry and
// uiArgument from above it).
//
//////////////////////////////////////////////////////////////////////////
void KernalThreadState(uint16 uiBottom, uint16 uiTop, uint32 uiStart, uint32 uiEntry, uint32 uiArgument, int32 iThreadDelta, SKernalCallState* psState)
{
	uint8*	puiBank;
	uint8*	puiFrame;

	puiBank = (uint8*)gpuiKernalCanaries;
	memcpy(puiBank + uiBottom, gauiKernalCanary, KERNAL_CANARY_SIZE);
	puiFrame = puiBank + uiTop + 1 - KERNAL_THREAD_FRAME_SIZE;
	puiFrame[0] = KERNAL_PROCESS_STATUS;
	puiFrame[1] = (uint8)uiStart;
	puiFrame[2] = (uint8)(uiStart >> 8);
	puiFrame[3] = (uint8)(uiStart >> 16);
	KernalPutLong(&puiFrame[4], uiEntry);
	KernalPutLong(&puiFrame[8], uiArgument);

	memset(psState, 0, sizeof(SKernalCallState));
	psState->sCall.uiUserS = (uint16)(uiTop - KERNAL_THREAD_FRAME_SIZE);
	psState->puiCanaries = gpuiKernalCanaries;
	psState->uiStackCanary = uiBottom;
	psState->iThreadDelta = iThreadDelta;
}


//////////////////////////////////////////////////////////////////////////
//
// Clears uiBytes of the running program's bank 0 from uiOffset (a new
// thread's thread_local data).
//
//////////////////////////////////////////////////////////////////////////
void KernalClearUser(uint16 uiOffset, uint16 uiBytes)
{
	memset((uint8*)gpuiKernalCanaries + uiOffset, 0, uiBytes);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the running process was interrupted with I set: the P its
// interrupt pushed on its stack, just above where gsKernalCall.uiUserS
// points.
//
//////////////////////////////////////////////////////////////////////////
bool KernalUserInterruptsOff(void)
{
	return (*KernalUserAddress((uint32)gsKernalCall.uiUserS + 1) & KERNAL_STATUS_I) != 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Puts the stack canary of psState's call (the running call's if psState
// is NULL) at uiOffset in its bank 0: a program's main stack's bottom
// moves as its threads' stacks come and go.
//
//////////////////////////////////////////////////////////////////////////
void KernalMoveStackCanary(SKernalCallState* psState, uint16 uiOffset)
{
	if (psState == NULL)
	{
		memcpy((uint8*)gpuiKernalCanaries + uiOffset, gauiKernalCanary, KERNAL_CANARY_SIZE);
		guiKernalStackCanary = uiOffset;
		KernalDebugStack(guiKernalProcess, uiOffset);
		return;
	}
	memcpy((uint8*)psState->puiCanaries + uiOffset, gauiKernalCanary, KERNAL_CANARY_SIZE);
	psState->uiStackCanary = uiOffset;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs an executable as a new process, a child of the running one, and
// waits for it to end.  Returns KERNAL_PROCESS_EXITED with its exit code
// (KERNAL_ENDED_EXIT_CODE if it was ended), KERNAL_PROCESS_STACK_OVERFLOW
// or KERNAL_PROCESS_NULL_WRITE if a kernal call found a canary changed
// or KERNAL_PROCESS_BAD_ACCESS if it read or wrote a bank it hasn't
// (the exit code 0), KERNAL_PROCESS_ENDED if the caller was asked to end
// while it waited (the process goes on), or why it couldn't run.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalRunExecutable(const char* szPath, const char* szArguments, uint16* puiExitCode)
{
	uint16	uiResult;
	uint8	uiProcess;

	uiResult = KernalCreateProcess(szPath, szArguments, 0, &uiProcess);
	if (uiResult != KERNAL_PROCESS_NONE)
	{
		return uiResult;
	}
	return KernalWaitForProcess(uiProcess, KERNAL_WAIT_FOREVER, puiExitCode);
}


//////////////////////////////////////////////////////////////////////////
//
// A program's arguments for a program it runs, at uiAddress in its memory,
// into szDest (KERNAL_COMMAND_LINE_SIZE): none if uiAddress is NULL.
// False if they are too long or not in its memory.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalUserArguments(uint32 uiAddress, char* szDest)
{
	szDest[0] = '\0';
	return (uiAddress == 0) || KernalUserString(uiAddress, szDest, KERNAL_COMMAND_LINE_SIZE);
}


//////////////////////////////////////////////////////////////////////////
//
// The execute call: the path, the arguments and where the exit code goes.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalCallExecute(void)
{
	char		szPath[KERNAL_MAX_PATH];
	char		szArguments[KERNAL_COMMAND_LINE_SIZE];
	uint32		uiExitCodeAddress;
	uint16		uiExitCode;
	uint16		uiResult;
	uint8		auiExitCode[2];

	if (!KernalUserString(KernalArgumentLong(0), szPath, KERNAL_MAX_PATH))
	{
		return KERNAL_PROCESS_NOT_FOUND;
	}
	if (!KernalUserArguments(KernalArgumentLong(4), szArguments))
	{
		return KERNAL_PROCESS_BAD_ARGUMENTS;
	}
	uiExitCodeAddress = KernalArgumentLong(8);

	uiExitCode = 0;
	uiResult = KernalRunExecutable(szPath, szArguments, &uiExitCode);
	auiExitCode[0] = (uint8)uiExitCode;
	auiExitCode[1] = (uint8)(uiExitCode >> 8);
	KernalCopyToUser(uiExitCodeAddress, auiExitCode, 2);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether another processor's caller may make program call uiCall here:
// giving the console, the clock's and the zone's calls, the ticks and the
// clock rate; not those on processes.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalCallForAnyProcessor(uint16 uiCall)
{
	return (uiCall == KERNAL_PROGRAM_CALL_GIVE_CONSOLE) || ((uiCall >= KERNAL_PROGRAM_CALL_GET_TIME) && (uiCall <= KERNAL_PROGRAM_CALL_CLOCK_RATE));
}


//////////////////////////////////////////////////////////////////////////
//
// A program call (HCP65User.h's SKernalProgramCall), whose block is at
// uiAddress in the running process's memory: start, wait for, end and
// list processes, sleep, give the console, the clock, the zone and the
// ticks.  Seldom code
// (HCP65Kernal.vcxproj's SeldomEntries), in main memory: a call is never
// made while the main bus is busy.
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalCallProgram(uint32 uiAddress)
{
	SKernalProgramCall	sCall;
	SKernalProgramInfo	sInfo;
	char				szPath[KERNAL_MAX_PATH];
	char				szArguments[KERNAL_COMMAND_LINE_SIZE];
	uint16				uiExitCode;
	uint16				uiResult;
	uint16				uiRemote;
	uint8				uiProcess;
	uint8				uiFlags;

	if (!KernalCopyFromUser((uint8*)&sCall, uiAddress, sizeof(SKernalProgramCall)))
	{
		return KERNAL_PROCESS_BAD_ADDRESS;
	}

	//C15: the list and ending a program go to its processor; another processor's call runs only those.
	if ((sCall.uiCall == KERNAL_PROGRAM_CALL_NEXT) || (sCall.uiCall == KERNAL_PROGRAM_CALL_END))
	{
		uiProcess = (uint8)(sCall.uiProgram >> KERNAL_PROGRAM_PROCESSOR_SHIFT);
		if (uiProcess != KernalProcessorNumber())
		{
			if ((uiProcess >= KERNAL_MAX_PROCESSORS) || !KernalForwardRunningCall(uiProcess, KERNAL_FORWARD_TICKS))
			{
				return (sCall.uiCall == KERNAL_PROGRAM_CALL_NEXT) ? KERNAL_RESULT_END : KERNAL_PROCESS_NOT_FOUND;
			}
			return gsKernalCall.uiA;
		}
	}
	else if (KernalIsCallerRemote() && !KernalCallForAnyProcessor(sCall.uiCall))
	{
		return KERNAL_PROCESS_BAD_ADDRESS;
	}

	uiResult = KERNAL_PROCESS_NONE;
	switch (sCall.uiCall)
	{
	case KERNAL_PROGRAM_CALL_START:
		if (!KernalUserString(sCall.uiPath, szPath, KERNAL_MAX_PATH))
		{
			return KERNAL_PROCESS_NOT_FOUND;
		}
		if (!KernalUserArguments(sCall.uiAddress, szArguments))
		{
			return KERNAL_PROCESS_BAD_ARGUMENTS;
		}
		//On the processor named (KERNAL_START_ON), or the least busy (C10); on another one (KernalProcessors.h) its ID
		//has the processor's number above.
		uiProcess = (uint8)(sCall.uiValue >> (16 + KERNAL_START_PROCESSOR_SHIFT));
		uiProcess = (uiProcess == 0) ? KernalPlaceProgram() : (uint8)(uiProcess - 1);
		uiFlags = KERNAL_PROCESS_BACKGROUND;
		if ((sCall.uiValue >> 16) & KERNAL_START_SHARE)
		{
			uiFlags |= KERNAL_PROCESS_SHARE;
		}
		if (uiProcess != KernalProcessorNumber())
		{
			uiRemote = 0;
			uiResult = KernalStartRemote(szPath, szArguments, uiFlags, uiProcess, &uiRemote);
			sCall.uiResult = uiRemote;
			break;
		}
		uiProcess = 0;
		uiResult = KernalCreateProcess(szPath, szArguments, uiFlags, &uiProcess);
		sCall.uiResult = uiProcess;
		break;

	case KERNAL_PROGRAM_CALL_WAIT:
		uiExitCode = 0;
		if (sCall.uiProgram >> KERNAL_PROGRAM_PROCESSOR_SHIFT)
		{
			uiResult = KernalWaitForRemote(sCall.uiProgram, sCall.uiValue, &uiExitCode);
		}
		else
		{
			uiResult = KernalWaitForProcess((uint8)sCall.uiProgram, sCall.uiValue, &uiExitCode);
		}
		sCall.uiResult = uiExitCode;
		break;

	case KERNAL_PROGRAM_CALL_END:
		return KernalEndProcess((uint8)sCall.uiProgram);

	case KERNAL_PROGRAM_CALL_NEXT:
		uiProcess = KernalNextProcess((uint8)sCall.uiProgram);
		if (uiProcess == 0)
		{
			return KERNAL_RESULT_END;
		}
		memset(&sInfo, 0, sizeof(SKernalProgramInfo));
		sInfo.uiProgram = (uint16)(((uint16)KernalProcessorNumber() << KERNAL_PROGRAM_PROCESSOR_SHIFT) | uiProcess);
		sInfo.uiParent = KernalProcessParent(uiProcess);
		sInfo.uiState = KernalProcessState(uiProcess);
		sInfo.bConsole = KernalForegroundID() == sInfo.uiProgram;
		//noinspection UnboundedFormat: the paths kept are KERNAL_MAX_PATH long, as this field is.
		strcpy(sInfo.szPath, KernalProcessPathOf(uiProcess));
		if (!KernalCopyToUser(sCall.uiAddress, (uint8*)&sInfo, sizeof(SKernalProgramInfo)))
		{
			return KERNAL_PROCESS_BAD_ADDRESS;
		}
		return KERNAL_PROCESS_NONE;

	case KERNAL_PROGRAM_CALL_SLEEP:
		return KernalSleepTicks(sCall.uiValue) ? KERNAL_PROCESS_NONE : KERNAL_PROCESS_ENDED;

	//C12: the foreground is MPU0's.  A satellite checks its own programs, as MPU0 can't.
	case KERNAL_PROGRAM_CALL_GIVE_CONSOLE:
		if (KernalProcessorNumber() == 0)
		{
			return KernalGiveForeground(sCall.uiProgram);
		}
		if (((sCall.uiProgram >> KERNAL_PROGRAM_PROCESSOR_SHIFT) == KernalProcessorNumber()) && !KernalIsLive((uint8)sCall.uiProgram))
		{
			return KERNAL_PROCESS_NOT_FOUND;
		}
		return KernalForwardRunningCall(0, KERNAL_FORWARD_TICKS) ? gsKernalCall.uiA : KERNAL_PROCESS_NO_PROCESSOR;

	case KERNAL_PROGRAM_CALL_ID:
		sCall.uiResult = ((uint32)KernalProcessorNumber() << KERNAL_PROGRAM_PROCESSOR_SHIFT) | guiKernalProcess;
		break;

	//The processor's own timer's ticks.
	case KERNAL_PROGRAM_CALL_TICKS:
		sCall.uiResult = KernalTicks();
		break;

	//The processor's own clock, measured at boot.
	case KERNAL_PROGRAM_CALL_CLOCK_RATE:
		sCall.uiResult = guiKernalClockRate;
		break;

	//The clock is MPU0's: a satellite's program's call is carried there.
	case KERNAL_PROGRAM_CALL_GET_TIME:
	case KERNAL_PROGRAM_CALL_SET_TIME:
	case KERNAL_PROGRAM_CALL_GET_ZONE:
	case KERNAL_PROGRAM_CALL_SET_ZONE:
		if (KernalProcessorNumber() != 0)
		{
			return KernalForwardRunningCall(0, KERNAL_FORWARD_TICKS) ? gsKernalCall.uiA : KERNAL_PROCESS_NO_PROCESSOR;
		}
		uiResult = KernalClockCall(&sCall);
		break;

	default:
		return KERNAL_PROCESS_BAD_ADDRESS;
	}
	KernalCopyToUser(uiAddress + KERNAL_PROGRAM_CALL_RESULT, (uint8*)&sCall.uiResult, sizeof(uint32));
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The file size call: the size in A (low) and X (high), $FFFFFFFF if the
// file isn't there.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalCallFileSize(void)
{
	char		szPath[KERNAL_MAX_PATH];
	CFatFile	cFile;
	CFatVolume*	pcVolume;
	const char*	szFile;
	uint32		uiSize;

	uiSize = 0xFFFFFFFF;
	if (KernalUserString(KernalArgumentLong(0), szPath, KERNAL_MAX_PATH))
	{
		//Its size on the card, whoever has it open.
		szFile = szPath;
		pcVolume = KernalPathVolume(&szFile);
		if (pcVolume && (KernalOpenOn(&cFile, pcVolume, szFile, FAT_FILE_ACCESS_READ) == FAT_SUCCESS))
		{
			uiSize = cFile.Size();
			cFile.Close();
		}
	}
	gsKernalCall.uiA = (uint16)uiSize;
	gsKernalCall.uiX = (uint16)(uiSize >> 16);
}


//////////////////////////////////////////////////////////////////////////
//
// The file load call: the path, the destination and the most to read.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalCallFileLoad(void)
{
	char		szPath[KERNAL_MAX_PATH];
	CFatFile	cFile;
	EFatCode	eResult;
	uint32		uiDest;
	uint32		uiMax;
	uint32		uiSize;
	uint16		uiResult;

	if (!KernalUserString(KernalArgumentLong(0), szPath, KERNAL_MAX_PATH))
	{
		return KERNAL_PROCESS_NOT_FOUND;
	}
	uiDest = KernalArgumentLong(4);
	uiMax = KernalArgumentLong(8);

	eResult = KernalOpenPath(&cFile, szPath, FAT_FILE_ACCESS_READ);
	if (eResult != FAT_SUCCESS)
	{
		return KernalOpenResult(eResult, KERNAL_PROCESS_NOT_FOUND);
	}
	uiSize = cFile.Size();
	uiResult = (uiSize <= uiMax) ? KERNAL_PROCESS_NONE : KERNAL_PROCESS_NO_MEMORY;
	uiSize = (uiSize < uiMax) ? uiSize : uiMax;
	if (uiResult == KERNAL_PROCESS_NONE)
	{
		uiResult = KernalReadFatToUser(&cFile, uiDest, uiSize);
	}
	cFile.Close();
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The file read call: the path, the offset in the file, the destination
// and the number of bytes, which must all be in the file.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalCallFileRead(void)
{
	char		szPath[KERNAL_MAX_PATH];
	CFatFile	cFile;
	EFatCode	eResult;
	uint32		uiOffset;
	uint32		uiDest;
	uint32		uiSize;
	uint32		uiFileSize;
	uint16		uiResult;

	if (!KernalUserString(KernalArgumentLong(0), szPath, KERNAL_MAX_PATH))
	{
		return KERNAL_PROCESS_NOT_FOUND;
	}
	uiOffset = KernalArgumentLong(4);
	uiDest = KernalArgumentLong(8);
	uiSize = KernalArgumentLong(12);

	eResult = KernalOpenPath(&cFile, szPath, FAT_FILE_ACCESS_READ);
	if (eResult != FAT_SUCCESS)
	{
		return KernalOpenResult(eResult, KERNAL_PROCESS_NOT_FOUND);
	}
	uiFileSize = cFile.Size();
	if ((uiOffset > uiFileSize) || (uiSize > uiFileSize - uiOffset) || (cFile.Seek(uiOffset, FAT_SEEK_START) != FAT_SUCCESS))
	{
		uiResult = KERNAL_PROCESS_BAD_FILE;
	}
	else
	{
		uiResult = KernalReadFatToUser(&cFile, uiDest, uiSize);
	}
	cFile.Close();
	return uiResult;
}


static uint8	guiKernalCallNumber;	//The running call's (KernalCopCall), and its COP's return address.
static uint32	guiKernalCallReturn;
static void		KernalCopDispatch(void);
static void		KernalForwardProcessCall(void);


//////////////////////////////////////////////////////////////////////////
//
// A COP from the process.  Its signature byte (the byte before the return
// address it pushed on its stack) is the call.
//
//////////////////////////////////////////////////////////////////////////
extern "C" void KernalCopCall(void)
{
	uint8*			puiFrame;

	//The copier's COP (KERNAL_CALL_COPIED): it has moved its span, back to KernalCopierMove.  Its frame and canaries
	//aren't the running process's.
	if (gbKernalCopierRunning)
	{
		gsKernalCall.uiExit = KERNAL_PROCESS_EXITED;
		return;
	}

	//The frame: P, PC low, PC high, then the program bank.
	puiFrame = KernalUserAddress((uint32)gsKernalCall.uiUserS + 1);
	KernalCallSeen((puiFrame[0] & KERNAL_STATUS_I) != 0);
	guiKernalCallReturn = (uint32)puiFrame[1] | ((uint32)puiFrame[2] << 8) | ((uint32)puiFrame[3] << 16);
	guiKernalCallNumber = *KernalUserAddress(guiKernalCallReturn - 1);
	gpuiKernalArguments = KernalUserAddress(gsKernalCall.uiA);

	//A process that has read or written a bank it hasn't, or written over a canary, is ended, whatever it called.  A bad
	//access is usually found by its interrupt (KernalPreemptCheck), but the process can have had I set.
	gsKernalCall.uiExit = KernalTakeBadAccess() ? KERNAL_PROCESS_BAD_ACCESS : KernalCheckCanaries();
	if (gsKernalCall.uiExit != KERNAL_PROCESS_NONE)
	{
		gsKernalCall.uiExitCode = 0;
		return;
	}

	//The calls that never sleep run on the file stack (KernalOnFileStack), the rest on the process's.  A satellite's
	//processes' file calls run on MPU0, which has the card (C4), and their screen calls, as the screen is MPU0's (C12):
	//the process sleeps for the answer, on its own stack.
	switch (guiKernalCallNumber)
	{
	case KERNAL_CALL_SCREEN:
		if (KernalProcessorNumber() != 0)
		{
			KernalForwardProcessCall();
			break;
		}
		KernalCopDispatch();
		break;

	case KERNAL_CALL_FILE_SIZE:
	case KERNAL_CALL_FILE_LOAD:
	case KERNAL_CALL_FILE_READ:
	case KERNAL_CALL_FILE:
		if (KernalProcessorNumber() != 0)
		{
			KernalForwardProcessCall();
			break;
		}
		KernalOnFileStack(KernalCopDispatch);
		break;

	case KERNAL_CALL_SYSTEM:
		KernalOnFileStack(KernalCopDispatch);
		break;

	default:
		KernalCopDispatch();
		break;
	}

	//A process asked to end while in its call ends instead of going back (Start.asm's KernalCop).
	if (KernalIsEndAsked() && (gsKernalCall.uiExit == KERNAL_PROCESS_NONE))
	{
		gsKernalCall.uiExit = KERNAL_PROCESS_EXITED;
		gsKernalCall.uiExitCode = KERNAL_ENDED_EXIT_CODE;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The forwarding context, for another processor on Mainboard Full
// (KernalProcessors.cpp, C4, C5): runs the call uiCall as the process
// calling it would, with the caller's banks (puiPage, its remap page) in
// uiProcess's page (one of the two kept for the other processors) and its
// registers, giving back the registers the call leaves.  uiCaller is the
// process the call is for (KernalCallerID).  The file calls run on the
// file stack, the device and program calls (the list and ending a
// program, C15), which can sleep, on the context's.  The
// context's call state is put back as it was.  False for a call that
// isn't forwarded, or arguments the page doesn't map.
//
//////////////////////////////////////////////////////////////////////////
bool KernalRunForwardedCall(uint8 uiProcess, uint8 uiCall, const uint8* puiPage, SKernalCall* psRegisters, uint16 uiCaller)
{
	SKernalCallState	sSaved;
	uint8				uiSavedProcess;
	uint8				uiSavedNumber;
	uint32				uiSavedReturn;
	bool				bRan;

	switch (uiCall)
	{
	case KERNAL_CALL_FILE_SIZE:
	case KERNAL_CALL_FILE_LOAD:
	case KERNAL_CALL_FILE_READ:
	case KERNAL_CALL_FILE:
	case KERNAL_CALL_DEVICE:
	case KERNAL_CALL_PROGRAM:
	case KERNAL_CALL_SCREEN:
		break;
	default:
		return false;
	}

	KernalSaveCallState(&sSaved);
	if (sSaved.puiCanaries)
	{
		//KernalLoadCallState puts the thread delta back: what is there now, not what the stack held.
		sSaved.iThreadDelta = *(int32*)((uint8*)sSaved.puiCanaries + KERNAL_THREAD_DELTA_ADDRESS);
	}
	guiKernalForwardPage = uiProcess;
	guiKernalForwardCaller = uiCaller;
	uiSavedProcess = guiKernalProcess;
	uiSavedNumber = guiKernalCallNumber;
	uiSavedReturn = guiKernalCallReturn;

	memcpy(KernalRemapPage(uiProcess), puiPage, KERNAL_REMAP_PAGE_SIZE);
	guiKernalProcess = uiProcess;
	gbKernalCopy = false;
	gsKernalCall.uiA = psRegisters->uiA;
	gsKernalCall.uiX = psRegisters->uiX;
	gsKernalCall.uiY = psRegisters->uiY;
	gsKernalCall.uiExit = KERNAL_PROCESS_NONE;
	gpuiKernalArguments = KernalUserAddress(gsKernalCall.uiA);
	guiKernalCallNumber = uiCall;
	guiKernalCallReturn = 0;
	bRan = (gpuiKernalArguments != NULL);
	if (bRan)
	{
		if ((uiCall == KERNAL_CALL_DEVICE) || (uiCall == KERNAL_CALL_PROGRAM) || (uiCall == KERNAL_CALL_SCREEN))
		{
			KernalCopDispatch();
		}
		else
		{
			KernalOnFileStack(KernalCopDispatch);
		}
		psRegisters->uiA = gsKernalCall.uiA;
		psRegisters->uiX = gsKernalCall.uiX;
		psRegisters->uiY = gsKernalCall.uiY;
	}

	guiKernalCallNumber = uiSavedNumber;
	guiKernalCallReturn = uiSavedReturn;
	KernalLoadCallState(&sSaved, uiSavedProcess);
	return bRan;
}


//////////////////////////////////////////////////////////////////////////
//
// The running call, run by processor uiTo as the caller would
// (KernalForwardCall), up to uiTicks, A, X and Y coming back as it left
// them.  False if it didn't run it.
//
//////////////////////////////////////////////////////////////////////////
bool KernalForwardRunningCall(uint8 uiTo, uint32 uiTicks)
{
	return KernalForwardCall(uiTo, guiKernalCallNumber, KernalRemapPage(guiKernalProcess), &gsKernalCall.uiA, &gsKernalCall.uiX, &gsKernalCall.uiY, uiTicks);
}


//////////////////////////////////////////////////////////////////////////
//
// The running process's call uiCall, with the registers in *psRegisters,
// run by processor uiTo as KernalForwardRunningCall does: for a call
// that forwards again after it has slept, when guiKernalCallNumber and
// gsKernalCall's registers may be another call's (C12).
//
//////////////////////////////////////////////////////////////////////////
bool KernalForwardCallAgain(uint8 uiTo, uint8 uiCall, SKernalCall* psRegisters, uint32 uiTicks)
{
	return KernalForwardCall(uiTo, uiCall, KernalRemapPage(guiKernalProcess), &psRegisters->uiA, &psRegisters->uiX, &psRegisters->uiY, uiTicks);
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite: the running process's file call, run by MPU0; A is $FFFF
// if MPU0 didn't run it.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalForwardProcessCall(void)
{
	if (!KernalForwardRunningCall(0, KERNAL_FORWARD_TICKS))
	{
		gsKernalCall.uiA = 0xFFFF;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The call KernalCopCall found (guiKernalCallNumber), its COP's return
// address guiKernalCallReturn.  They are read before anything sleeps.
// The calls' handlers are KERNAL_NO_INLINE: inlined, all their locals were in
// this one frame (2.4KB, 2026-12-09), on every process's kernal stack.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalCopDispatch(void)
{
	bool	bWatched;

	switch (guiKernalCallNumber)
	{
	case KERNAL_CALL_EXIT:
		gsKernalCall.uiExitCode = gsKernalCall.uiA;
		gsKernalCall.uiExit = KERNAL_PROCESS_EXITED;
		break;

	case KERNAL_CALL_PUT_VALUE:
		gsKernalStatus.uiUserValue = KernalArgumentWord(0);
		break;

	case KERNAL_CALL_EXECUTE:
		gsKernalCall.uiA = KernalCallExecute();
		break;

	case KERNAL_CALL_FILE_SIZE:
		KernalCallFileSize();
		break;

	case KERNAL_CALL_FILE_LOAD:
		gsKernalCall.uiA = KernalCallFileLoad();
		break;

	case KERNAL_CALL_FILE_READ:
		gsKernalCall.uiA = KernalCallFileRead();
		break;

	case KERNAL_CALL_DEVICE:
		gsKernalCall.uiA = KernalCallDevice(KernalArgumentLong(0));
		break;

	case KERNAL_CALL_SYSTEM:
		gsKernalCall.uiA = KernalCallSystem(KernalArgumentLong(0));
		break;

	case KERNAL_CALL_SCREEN:
		gsKernalCall.uiA = gcKernalScreen.Call(KernalArgumentLong(0));
		break;

	case KERNAL_CALL_FILE:
		gsKernalCall.uiA = KernalCallFile(KernalArgumentLong(0));
		break;

	case KERNAL_CALL_PROGRAM:
		gsKernalCall.uiA = KernalCallProgram(KernalArgumentLong(0));
		break;

	case KERNAL_CALL_THREAD:
		gsKernalCall.uiA = KernalCallThread(KernalArgumentLong(0));
		break;

	case KERNAL_CALL_YIELD:
		KernalYield();
		break;

	case KERNAL_CALL_WAIT_ADDRESS:
		gsKernalCall.uiA = KernalWaitOnAddress(KernalArgumentLong(0), KernalArgumentWord(4), KernalArgumentLong(6));
		break;

	case KERNAL_CALL_WAKE_ADDRESS:
		gsKernalCall.uiA = KernalWakeAddress(KernalArgumentLong(0), KernalArgumentWord(4));
		break;

	case KERNAL_CALL_BREAK:
		//The COP is the two bytes before its return address.
		bWatched = KernalDebugBreak(guiKernalProcess, guiKernalCallReturn - 2);
		if (!bWatched && (KernalArgumentWord(0) == KERNAL_BREAK_GO_ON))
		{
			gsKernalCall.uiA = 0;
		}
		else
		{
			gsKernalCall.uiExitCode = KERNAL_BREAK_EXIT_CODE;
			gsKernalCall.uiExit = KERNAL_PROCESS_EXITED;
		}
		break;

	default:
		gsKernalCall.uiA = 0xFFFF;
		break;
	}
}

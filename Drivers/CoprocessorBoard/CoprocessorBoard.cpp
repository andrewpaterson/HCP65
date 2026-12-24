#include <string.h>
#include "KernalMemory.h"
#include "KernalProcess.h"
#include "KernalSystemCalls.h"
#include "KernalDebug.h"
#include "User/HCP65User.h"
#include "CoprocessorBoard.h"


//////////////////////////////////////////////////////////////////////////
//
// Every coprocessor stopped, its memory the driver's and held in reset,
// whatever the board was left in (CRun first, then CAccess); the board
// enabled with its interrupt on and every INT cleared.  Each coprocessor
// fitted is a unit, opened by a process of its own.  Its interrupt is
// trusted.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocessorBoard::Init(SKernalDevice* psDevice, uint16 uiSlot)
{
	uint16	uiResult;
	uint16	i;

	uiResult = CKernalDriver::Init(psDevice, uiSlot);
	mbSeparateUnits = true;
	mbUngatedWait = true;
	muiMemory = ((psDevice->uiWindow != KERNAL_NO_WINDOW) && (psDevice->uiWindow != 0)) ? (uint32)psDevice->uiWindow * COPROCESSOR_BOARD_WINDOW_SIZE : 0;
	muiFitted = (uint8)(mpuiRegisters[COPROCESSOR_BOARD_STATE_HIGH] & 0x0F);
	for (i = 0; i < COPROCESSOR_BOARD_UNITS; i++)
	{
		mauiTouched[i] = 0;
		mauiMapped[i] = 0;
		mauiLoaded[i] = 0;
	}

	muiRegister = mpuiRegisters[COPROCESSOR_BOARD_REGISTER];
	WriteRegister((uint8)(muiRegister | 0xF0));
	WriteRegister(0xFF);
	WriteFlags(COPROCESSOR_BOARD_FLAG_ENABLE | COPROCESSOR_BOARD_FLAG_INTERRUPT);
	for (i = 0; i < COPROCESSOR_BOARD_UNITS; i++)
	{
		mpuiRegisters[COPROCESSOR_BOARD_CLEAR + i] = 0;
	}
	mpuiRegisters[COPROCESSOR_BOARD_CLEAR_INTERRUPT] = 0;
	SetInterrupt(&mpuiRegisters[COPROCESSOR_BOARD_FLAGS], true);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Every coprocessor reset before the board is held in reset.
//
//////////////////////////////////////////////////////////////////////////
void CKernalCoprocessorBoard::Kill(void)
{
	uint16	i;

	for (i = 0; i < COPROCESSOR_BOARD_UNITS; i++)
	{
		Reset(i);
	}
	WriteFlags(0);
	CKernalDriver::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Up to the last coprocessor fitted (OpenUnit refuses one that isn't).
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocessorBoard::NumUnits(void) const
{
	uint16	uiUnits;

	uiUnits = COPROCESSOR_BOARD_UNITS;
	while ((uiUnits > 0) && !(muiFitted & (1 << (uiUnits - 1))))
	{
		uiUnits--;
	}
	return uiUnits;
}


//////////////////////////////////////////////////////////////////////////
//
// A coprocessor touched COPROCESSOR_TOUCH_ADDRESS: each INT set is
// cleared and remembered for Wait, then the board's interrupt.  INT is
// level, so Clear Interrupt alone wouldn't quieten it.  Trusted: only the
// board's registers and MPU RAM.
//
//////////////////////////////////////////////////////////////////////////
void CKernalCoprocessorBoard::Interrupt(void)
{
	uint8	uiInts;
	uint16	i;

	uiInts = (uint8)(mpuiRegisters[COPROCESSOR_BOARD_STATE_LOW] & 0x0F);
	for (i = 0; i < COPROCESSOR_BOARD_UNITS; i++)
	{
		if (uiInts & (1 << i))
		{
			mpuiRegisters[COPROCESSOR_BOARD_CLEAR + i] = 0;
			mauiTouched[i] = 1;
		}
	}
	mpuiRegisters[COPROCESSOR_BOARD_CLEAR_INTERRUPT] = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes of the coprocessor's memory from address uiOffset to the
// running process's memory at uiUserAddress.  KERNAL_DRIVER_BAD_ARGUMENT
// while it runs (its memory is its own), past its memory's end, if the
// board has no window or the process's memory ran out.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocessorBoard::Read(uint16 uiUnit, uint32 uiOffset, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone)
{
	uint8*	puiMemory;

	puiMemory = Memory(uiUnit, uiOffset, uiLength);
	if (!puiMemory || !Copy(puiMemory, uiUserAddress, uiLength, true))
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	*puiDone = uiLength;
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes from the running process's memory at uiUserAddress to
// the coprocessor's at address uiOffset, as Read refuses.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocessorBoard::Write(uint16 uiUnit, uint32 uiOffset, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone)
{
	uint8*	puiMemory;

	puiMemory = Memory(uiUnit, uiOffset, uiLength);
	if (!puiMemory || !Copy(puiMemory, uiUserAddress, uiLength, false))
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	*puiDone = uiLength;
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes between the stopped coprocessor's memory at puiMemory
// (Memory's) and the running process's at uiUserAddress.  A Blitter or
// Graphics Board makes the copy if there is one (2 cycles a byte, the
// processor's 7), as the window is main memory to it too, and every
// processor's share a long one (KernalShareCopy); from
// the first of the process's memory the board can't reach (a low bank, or
// the kernal's own in MPU RAM) the processor makes the rest.  False if the
// process's memory ran out.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalCoprocessorBoard::Copy(uint8* puiMemory, uint32 uiUserAddress, uint32 uiLength, bool bToUser)
{
	uint8*	puiUser;
	uint32	uiCount;

	while ((uiLength > 0) && KernalHasCopyBoard())
	{
		puiUser = KernalUserPointer(uiUserAddress, &uiCount);
		if ((uint32)puiUser < ((uint32)KERNAL_MAIN_MEMORY_BANK << 16))
		{
			break;
		}
		uiCount = (uiCount < uiLength) ? uiCount : uiLength;
		uiCount = (uiCount < KERNAL_MAIN_COPY_MOST) ? uiCount : KERNAL_MAIN_COPY_MOST;
		if (bToUser)
		{
			KernalShareCopy(puiUser, puiMemory, (uint16)uiCount, KERNAL_COPY_OPAQUE, uiLength > uiCount);
		}
		else
		{
			KernalShareCopy(puiMemory, puiUser, (uint16)uiCount, KERNAL_COPY_OPAQUE, uiLength > uiCount);
		}
		puiMemory += uiCount;
		uiUserAddress += uiCount;
		uiLength -= uiCount;
	}
	KernalFinishCopies();
	return bToUser ? KernalCopyToUser(uiUserAddress, puiMemory, uiLength) : KernalCopyFromUser(puiMemory, uiUserAddress, uiLength);
}


//////////////////////////////////////////////////////////////////////////
//
// COPROCESSOR_BOARD_RESET, _RUN, _STOP and _STATE (its result).
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocessorBoard::Control(uint16 uiUnit, uint16 uiCode, uint32 uiValue, uint32* puiResult)
{
	switch (uiCode)
	{
	case COPROCESSOR_BOARD_RESET:
		Reset(uiUnit);
		return KERNAL_DRIVER_SUCCESS;
	case COPROCESSOR_BOARD_RUN:
		return Run(uiUnit);
	case COPROCESSOR_BOARD_STOP:
		Stop(uiUnit);
		return KERNAL_DRIVER_SUCCESS;
	case COPROCESSOR_BOARD_STATE:
		*puiResult = State(uiUnit);
		return KERNAL_DRIVER_SUCCESS;
	case COPROCESSOR_BOARD_LOAD:
		return Load(uiUnit, uiValue, puiResult);
	case COPROCESSOR_BOARD_MAP:
		return Map(uiUnit, puiResult);
	case COPROCESSOR_BOARD_UNMAP:
		Unmap(uiUnit);
		return KERNAL_DRIVER_SUCCESS;
	}
	return KERNAL_DRIVER_NOT_SUPPORTED;
}


//////////////////////////////////////////////////////////////////////////
//
// Waits until the coprocessor touches COPROCESSOR_TOUCH_ADDRESS, or has
// since it was run or last waited for, for up to uiTicks:
// KERNAL_DRIVER_TIMEOUT if it didn't.  The touch is used up.  Others use
// the board meanwhile (mbUngatedWait): if the unit was closed, by another
// of its process's threads, and is nobody's or another's now, the touch
// isn't this wait's and it gives KERNAL_DRIVER_NOT_OPEN.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocessorBoard::Wait(uint16 uiUnit, uint32 uiValue, uint16 uiTicks)
{
	uint16	uiResult;
	uint8	uiOwner;

	uiOwner = mauiOwners[uiUnit];
	uiResult = WaitFor(uiUnit, uiOwner, uiTicks);
	if (mauiOwners[uiUnit] != uiOwner)
	{
		return KERNAL_DRIVER_NOT_OPEN;
	}
	if (uiResult == KERNAL_DRIVER_SUCCESS)
	{
		mauiTouched[uiUnit] = 0;
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// A unit is a coprocessor fitted.  Opened, it is reset (as Close leaves
// it): its program is loaded next.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocessorBoard::OpenUnit(uint16 uiUnit)
{
	if (!(muiFitted & (1 << uiUnit)))
	{
		return KERNAL_DRIVER_BAD_UNIT;
	}
	Reset(uiUnit);
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Let go, by its process or when it ended: unmapped, held in reset.
//
//////////////////////////////////////////////////////////////////////////
void CKernalCoprocessorBoard::CloseUnit(uint16 uiUnit)
{
	Unmap(uiUnit);
	Reset(uiUnit);
}


//////////////////////////////////////////////////////////////////////////
//
// The coprocessor has touched COPROCESSOR_TOUCH_ADDRESS (Interrupt), or
// isn't uiValue's any more (Wait).
//
//////////////////////////////////////////////////////////////////////////
bool CKernalCoprocessorBoard::IsWaitOver(uint16 uiUnit, uint32 uiValue)
{
	return (mauiTouched[uiUnit] != 0) || (mauiOwners[uiUnit] != (uint8)uiValue);
}


//////////////////////////////////////////////////////////////////////////
//
// Stopped, its memory the driver's, then held in reset; no touch is left
// over.  If it had a program the debug port is told it has none.
//
//////////////////////////////////////////////////////////////////////////
void CKernalCoprocessorBoard::Reset(uint16 uiUnit)
{
	Stop(uiUnit);
	WriteFlags((uint8)(muiFlags & ~(1 << uiUnit)));
	mpuiRegisters[COPROCESSOR_BOARD_CLEAR + uiUnit] = 0;
	mauiTouched[uiUnit] = 0;
	if (mauiLoaded[uiUnit])
	{
		mauiLoaded[uiUnit] = 0;
		KernalDebugCoprocessor(muiSlot, uiUnit, "");
	}
}


//////////////////////////////////////////////////////////////////////////
//
// COPROCESSOR_BOARD_LOAD: the unit reset, then the coprocessor program
// at the running process's path uiPath (a kernel address when the
// kernal has it open, KERNAL_DRIVER_KERNAL_OWNER) read into its memory by the
// kernal (KernalLoadPlacedObject).  Its header must be there, loaded
// (the header's place is cleared first, so an earlier program's doesn't
// count).  A program that uses the maths tables gets the kernal's copied
// to COPROCESSOR_TABLES_ADDRESS (KernalCopyMathTables).  The debug port is
// told which program it has, before it runs.  The job block's address in
// *puiJob.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocessorBoard::Load(uint16 uiUnit, uint32 uiPath, uint32* puiJob)
{
	static char			szPath[COPROCESSOR_BOARD_PATH_LENGTH];
	SCoprocessorHeader*	psHeader;
	uint16				uiResult;

	Reset(uiUnit);
	psHeader = (SCoprocessorHeader*)Memory(uiUnit, COPROCESSOR_HEADER_ADDRESS, sizeof(SCoprocessorHeader));
	if (!psHeader)
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	if (mauiOwners[uiUnit] == KERNAL_DRIVER_KERNAL_OWNER)
	{
		if (!uiPath || (strlen((const char*)uiPath) >= COPROCESSOR_BOARD_PATH_LENGTH))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		//noinspection UnboundedFormat: its length is tested just above.
		strcpy(szPath, (const char*)uiPath);
	}
	else if (!KernalUserString(uiPath, szPath, COPROCESSOR_BOARD_PATH_LENGTH))
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	memset(psHeader, 0, sizeof(SCoprocessorHeader));
	uiResult = KernalLoadPlacedObject(szPath, Memory(uiUnit, 0, COPROCESSOR_MEMORY_SIZE), COPROCESSOR_MEMORY_SIZE);
	if (uiResult == KERNAL_PROCESS_NOT_FOUND)
	{
		return KERNAL_DRIVER_NOT_FOUND;
	}
	if (uiResult == KERNAL_PROCESS_BAD_ADDRESS)
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	if (uiResult != KERNAL_PROCESS_NONE)
	{
		return KERNAL_DRIVER_FAILED;
	}
	if ((psHeader->uiMagic != COPROCESSOR_HEADER_MAGIC) || (psHeader->uiState != COPROCESSOR_PROGRAM_LOADED))
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	if ((psHeader->uiFlags & COPROCESSOR_FLAG_MATH_TABLES) &&
		(KernalCopyMathTables(Memory(uiUnit, COPROCESSOR_TABLES_ADDRESS, COPROCESSOR_TABLES_SIZE)) != KERNAL_RESULT_SUCCESS))
	{
		return KERNAL_DRIVER_FAILED;
	}
	*puiJob = psHeader->uiJob;
	mauiLoaded[uiUnit] = 1;
	KernalDebugCoprocessor(muiSlot, uiUnit, szPath);
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Its memory given back, out of reset (it starts from its reset vector)
// and then its clock: it goes on from where it stopped, or starts.  A
// touch from before is forgotten.  KERNAL_DRIVER_IN_USE while its
// memory is mapped into its process (Map).
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocessorBoard::Run(uint16 uiUnit)
{
	if (mauiMapped[uiUnit] != 0)
	{
		return KERNAL_DRIVER_IN_USE;
	}
	mpuiRegisters[COPROCESSOR_BOARD_CLEAR + uiUnit] = 0;
	mauiTouched[uiUnit] = 0;
	WriteRegister((uint8)(muiRegister & ~(COPROCESSOR_BOARD_ACCESS << uiUnit)));
	WriteFlags((uint8)(muiFlags | (1 << uiUnit)));
	WriteRegister((uint8)(muiRegister & ~(COPROCESSOR_BOARD_RUN_STOPPED << uiUnit)));
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// COPROCESSOR_BOARD_MAP: the stopped coprocessor's 1MB, 16 of the
// window's banks, mapped into the process that has it open
// (KernalMapDeviceBanks); *puiAddress is where.  Mapped already, where it
// is.  KERNAL_DRIVER_IN_USE while it runs, KERNAL_DRIVER_FAILED if the
// process has no room for it.  The kernal (KERNAL_DRIVER_KERNAL_OWNER) is
// given its kernel address.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocessorBoard::Map(uint16 uiUnit, uint32* puiAddress)
{
	uint8*	puiMemory;

	if (mauiMapped[uiUnit] != 0)
	{
		*puiAddress = mauiMapped[uiUnit];
		return KERNAL_DRIVER_SUCCESS;
	}
	puiMemory = Memory(uiUnit, 0, COPROCESSOR_MEMORY_SIZE);
	if (!puiMemory)
	{
		return muiMemory ? KERNAL_DRIVER_IN_USE : KERNAL_DRIVER_NOT_SUPPORTED;
	}
	if (mauiOwners[uiUnit] == KERNAL_DRIVER_KERNAL_OWNER)
	{
		*puiAddress = (uint32)puiMemory;
	}
	else if (KernalMapDeviceBanks(mauiOwners[uiUnit], (uint8)((uint32)puiMemory >> 16), COPROCESSOR_MEMORY_SIZE >> 16, puiAddress) != KERNAL_PROCESS_NONE)
	{
		return KERNAL_DRIVER_FAILED;
	}
	mauiMapped[uiUnit] = *puiAddress;
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// COPROCESSOR_BOARD_UNMAP: Map's mapping taken out of its process (the
// kernal's needs nothing taken out).
//
//////////////////////////////////////////////////////////////////////////
void CKernalCoprocessorBoard::Unmap(uint16 uiUnit)
{
	if ((mauiMapped[uiUnit] != 0) && (mauiOwners[uiUnit] != KERNAL_DRIVER_KERNAL_OWNER))
	{
		KernalUnmapDeviceBanks(mauiOwners[uiUnit], mauiMapped[uiUnit], (uint8)((muiMemory + (uint32)uiUnit * COPROCESSOR_MEMORY_SIZE) >> 16), COPROCESSOR_MEMORY_SIZE >> 16);
	}
	mauiMapped[uiUnit] = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Its clock stopped, then its memory the driver's (Faults 10: separate
// writes).
//
//////////////////////////////////////////////////////////////////////////
void CKernalCoprocessorBoard::Stop(uint16 uiUnit)
{
	WriteRegister((uint8)(muiRegister | (COPROCESSOR_BOARD_RUN_STOPPED << uiUnit)));
	WriteRegister((uint8)(muiRegister | (COPROCESSOR_BOARD_ACCESS << uiUnit)));
}


//////////////////////////////////////////////////////////////////////////
//
// COPROCESSOR_STATE_*.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocessorBoard::State(uint16 uiUnit)
{
	uint16	uiState;

	uiState = 0;
	if (!(muiFlags & (1 << uiUnit)))
	{
		uiState |= COPROCESSOR_STATE_RESET;
	}
	else if (!(muiRegister & ((COPROCESSOR_BOARD_RUN_STOPPED | COPROCESSOR_BOARD_ACCESS) << uiUnit)))
	{
		uiState |= COPROCESSOR_STATE_RUNNING;
	}
	if (mauiTouched[uiUnit])
	{
		uiState |= COPROCESSOR_STATE_TOUCHED;
	}
	return uiState;
}


//////////////////////////////////////////////////////////////////////////
//
// Where the coprocessor's memory from uiOffset is in kernel mode, if
// uiLength bytes of it are there and it is the driver's: NULL while it
// runs, past its end or if the board has no window.
//
//////////////////////////////////////////////////////////////////////////
uint8* CKernalCoprocessorBoard::Memory(uint16 uiUnit, uint32 uiOffset, uint32 uiLength)
{
	if (!muiMemory || !(muiRegister & (COPROCESSOR_BOARD_ACCESS << uiUnit)))
	{
		return NULL;
	}
	if ((uiOffset > COPROCESSOR_MEMORY_SIZE) || (uiLength > COPROCESSOR_MEMORY_SIZE - uiOffset))
	{
		return NULL;
	}
	return (uint8*)(muiMemory + (uint32)uiUnit * COPROCESSOR_MEMORY_SIZE + uiOffset);
}


//////////////////////////////////////////////////////////////////////////
//
// The board's Register (CAccess 0-3, CRun 0-3) and Flags, kept as written.
//
//////////////////////////////////////////////////////////////////////////
void CKernalCoprocessorBoard::WriteRegister(uint8 uiRegister)
{
	muiRegister = uiRegister;
	mpuiRegisters[COPROCESSOR_BOARD_REGISTER] = uiRegister;
}


void CKernalCoprocessorBoard::WriteFlags(uint8 uiFlags)
{
	muiFlags = uiFlags;
	mpuiRegisters[COPROCESSOR_BOARD_FLAGS] = uiFlags;
}


//The drivers of the Coprocessor Boards, in slot order.
static CKernalCoprocessorBoard	gacCoprocessorBoards[COPROCESSOR_BOARD_MAX_BOARDS];


//////////////////////////////////////////////////////////////////////////
//
// The kernal's loader calls it, once the driver is in place and its
// globals are constructed, for each board it drives: the driver of the
// uiIndex'th, NULL if there are too many.
//
//////////////////////////////////////////////////////////////////////////
extern "C" CKernalDriver* KernalCreateDriver(uint16 uiIndex)
{
	return (uiIndex < COPROCESSOR_BOARD_MAX_BOARDS) ? &gacCoprocessorBoards[uiIndex] : NULL;
}

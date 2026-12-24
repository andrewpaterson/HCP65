#include "User/HCP65SoundBoard.h"
#include "KernalInterrupts.h"
#include "KernalProcess.h"
#include "SoundBoard.h"


//The sample RAMs' offsets in the slot (HCP65Lib/HCP65Audio.h).
#define SOUND_RAM_A					0x10000
#define SOUND_RAM_B					0x18000


//The board's assembly (SoundBoardAudio.asm).
extern "C" void		KernalAudioCopy(uint8* puiDest, uint8* puiSource, uint16 uiCount);
extern "C" void		KernalAudioSetRegister(uint8* puiRegisters, uint16 uiRegister, uint16 uiValue);
extern "C" uint16	KernalAudioGetCounter(uint8* puiRegisters);


//////////////////////////////////////////////////////////////////////////
//
// The board starts disabled; its interrupt is trusted.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalSoundBoard::Init(SKernalDevice* psDevice, uint16 uiSlot)
{
	uint16	uiResult;

	uiResult = CKernalDriver::Init(psDevice, uiSlot);
	mbInterrupt = false;
	SetInterrupt(&mpuiRegisters[SOUND_BOARD_FLAGS], true);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalSoundBoard::NumUnits(void) const
{
	return 2;
}


//////////////////////////////////////////////////////////////////////////
//
// The counter reached the Interrupt address.  Interrupt enable off, the
// interrupt cleared, and the Wait told.  Trusted: only the board's
// registers and MPU RAM.
//
//////////////////////////////////////////////////////////////////////////
void CKernalSoundBoard::Interrupt(void)
{
	mpuiRegisters[SOUND_BOARD_FLAGS] = (uint8)(mpuiRegisters[SOUND_BOARD_FLAGS] & ~SOUND_BOARD_FLAG_INTERRUPT);
	mpuiRegisters[SOUND_BOARD_CLEAR_INTERRUPT] = 0;
	mbInterrupt = true;
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength samples from the running process's memory at uiUserAddress to
// the unit's RAM at uiOffset, wrapping at its end.  KERNAL_DRIVER_BAD_ARGUMENT
// if the process's memory ran out first.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalSoundBoard::Write(uint16 uiUnit, uint32 uiOffset, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone)
{
	uint8*	puiRAM;
	uint16	uiPart;
	uint16	uiCopied;

	puiRAM = (uint8*)(mpsDevice->uiAddress + ((uiUnit == SOUND_BOARD_LEFT) ? SOUND_RAM_A : SOUND_RAM_B));
	uiOffset &= SOUND_BOARD_RAM_SIZE - 1;
	while (uiLength > 0)
	{
		uiPart = (uint16)(SOUND_BOARD_RAM_SIZE - uiOffset);
		uiPart = (uiPart < uiLength) ? uiPart : (uint16)uiLength;
		uiCopied = CopyFromUser(&puiRAM[uiOffset], uiUserAddress, uiPart);
		*puiDone += uiCopied;
		if (uiCopied != uiPart)
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		uiUserAddress += uiPart;
		uiLength -= uiPart;
		uiOffset = 0;
	}
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// SOUND_BOARD_SET_REGISTER + n writes register n; SOUND_BOARD_GET_COUNTER
// reads the counter.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalSoundBoard::Control(uint16 uiUnit, uint16 uiCode, uint32 uiValue, uint32* puiResult)
{
	if (uiCode < SOUND_BOARD_SET_REGISTER + SOUND_BOARD_NUM_REGISTERS)
	{
		KernalAudioSetRegister((uint8*)mpuiRegisters, uiCode - SOUND_BOARD_SET_REGISTER, (uint16)uiValue);
		return KERNAL_DRIVER_SUCCESS;
	}
	if (uiCode == SOUND_BOARD_GET_COUNTER)
	{
		*puiResult = KernalAudioGetCounter((uint8*)mpuiRegisters);
		return KERNAL_DRIVER_SUCCESS;
	}
	return KERNAL_DRIVER_NOT_SUPPORTED;
}


//////////////////////////////////////////////////////////////////////////
//
// Waits for the counter to reach the address uiValue (0 to $7FFF), or
// uiTicks: it may have passed it already.  KERNAL_DRIVER_TIMEOUT if it
// didn't interrupt.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalSoundBoard::Wait(uint16 uiUnit, uint32 uiValue, uint16 uiTicks)
{
	uint16	uiResult;

	mbInterrupt = false;
	mpuiRegisters[SOUND_BOARD_INTERRUPT_LOW] = (uint8)uiValue;
	mpuiRegisters[SOUND_BOARD_INTERRUPT_HIGH] = (uint8)(uiValue >> 8);
	mpuiRegisters[SOUND_BOARD_FLAGS] = (uint8)(mpuiRegisters[SOUND_BOARD_FLAGS] | SOUND_BOARD_FLAG_INTERRUPT);

	uiResult = WaitFor(uiUnit, uiValue, uiTicks);
	mpuiRegisters[SOUND_BOARD_FLAGS] = (uint8)(mpuiRegisters[SOUND_BOARD_FLAGS] & ~SOUND_BOARD_FLAG_INTERRUPT);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The counter has reached the address Wait gave it (the interrupt).
//
//////////////////////////////////////////////////////////////////////////
bool CKernalSoundBoard::IsWaitOver(uint16 uiUnit, uint32 uiValue)
{
	return mbInterrupt;
}


//////////////////////////////////////////////////////////////////////////
//
// Copies uiLength samples from the running process's memory at uiAddress
// to the board (KernalAudioCopy), a run in one of its banks at a time (a
// low bank's through the bounce buffer).  Returns how many it copied:
// fewer if the process's memory ran out.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalSoundBoard::CopyFromUser(uint8* puiDest, uint32 uiAddress, uint16 uiLength)
{
	uint8*	puiSource;
	uint32	uiInBank;
	uint16	uiCopied;

	uiCopied = 0;
	while (uiLength > 0)
	{
		puiSource = KernalUserPointer(uiAddress, &uiInBank);
		if (!puiSource)
		{
			uiInBank = 0x10000 - (uiAddress & 0xFFFF);
			uiInBank = (uiInBank < KERNAL_USER_BOUNCE_SIZE) ? uiInBank : KERNAL_USER_BOUNCE_SIZE;
			uiInBank = (uiInBank < uiLength) ? uiInBank : uiLength;
			puiSource = KernalUserToBounce(uiAddress, uiInBank);
			if (!puiSource)
			{
				return uiCopied;
			}
		}
		uiInBank = (uiInBank < uiLength) ? uiInBank : uiLength;
		KernalAudioCopy(puiDest, puiSource, (uint16)uiInBank);
		uiAddress += uiInBank;
		puiDest += uiInBank;
		uiCopied = (uint16)(uiCopied + uiInBank);
		uiLength = (uint16)(uiLength - uiInBank);
	}
	return uiCopied;
}


//The drivers of the sound boards, in slot order.
static CKernalSoundBoard	gacSoundBoards[SOUND_BOARD_MAX_BOARDS];


//////////////////////////////////////////////////////////////////////////
//
// The kernal's loader calls it, once the driver is in place and its
// globals are constructed, for each board it drives: the driver of the
// uiIndex'th, NULL if there are too many.
//
//////////////////////////////////////////////////////////////////////////
extern "C" CKernalDriver* KernalCreateDriver(uint16 uiIndex)
{
	return (uiIndex < SOUND_BOARD_MAX_BOARDS) ? &gacSoundBoards[uiIndex] : NULL;
}

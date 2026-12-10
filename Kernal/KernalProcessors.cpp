#include <string.h>
#include "BaseLib/FatFile.h"
#include "BaseLib/GlobalMemory.h"
#include "BaseLib/TrueMallocator.h"
#include "KernalInterrupts.h"
#include "KernalMemory.h"
#include "Kernal.h"
#include "KernalStartUp.h"
#include "KernalProcessors.h"


#define KERNAL_PROCESSOR_FULL_ADDRESS	(KERNAL_REGISTERS + (uint32)KERNAL_PROCESSOR_DEVICE_SLOT * KERNAL_SMALL_SLOT_SIZE)	//32 bit: int is 16.
#define KERNAL_PROCESSOR_FULL			((volatile uint8*)KERNAL_PROCESSOR_FULL_ADDRESS)
#define KERNAL_PROCESSOR_NO_MPU3		0x04		//The resets' D2: MPU3 isn't fitted, so it stays held.


//////////////////////////////////////////////////////////////////////////
//
// Whether MPU0 is on Mainboard Full (Q20): its device 7, the Processor
// Full Device, has no device ROM, so its resets register is probed.  After
// a reset it holds MPU1 to MPU3 ($07), and a write of $07 reads back; an
// empty slot (the Small Mainboard's) reads $FF.  Device 7 is left enabled
// on Mainboard Full: putting the device back in reset would hold MPU1 and
// MPU2 again.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalIsMainboardFull(void)
{
	KernalEnableDevice(KERNAL_PROCESSOR_DEVICE_SLOT);
	if (KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] == KERNAL_PROCESSOR_ALL_HELD)
	{
		KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] = KERNAL_PROCESSOR_ALL_HELD;
		if (KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] == KERNAL_PROCESSOR_ALL_HELD)
		{
			return true;
		}
	}
	KernalDisableDevice(KERNAL_PROCESSOR_DEVICE_SLOT);
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Reads the file szFile, all of it, as psBlock's part uiPart, at uiOffset
// from the block's start and run at uiAddress, if it is no bigger than
// uiMaxSize and fits in the block.  The offset of the byte after it, 0 if
// it couldn't be read.
//
//////////////////////////////////////////////////////////////////////////
static uint32 KernalReadBootPart(SKernalBootBlock* psBlock, uint16 uiPart, const char* szFile, uint32 uiAddress, uint32 uiOffset, uint32 uiMaxSize)
{
	SKernalBootPart*	psPart;
	CFatFile			cFile;
	uint32				uiSize;
	lsize				uiRead;
	bool				bRead;

	cFile.Init(&gcKernalVolume);
	if (cFile.Open(szFile, FAT_FILE_ACCESS_READ) != FAT_SUCCESS)
	{
		return 0;
	}
	uiSize = cFile.Size();
	if ((uiSize == 0) || (uiSize > uiMaxSize) || (uiOffset + uiSize > ((uint32)KERNAL_BOOT_BLOCK_BANKS << 16)))
	{
		cFile.Close();
		return 0;
	}
	uiRead = 0;
	bRead = (cFile.Read((uint8*)psBlock + uiOffset, uiSize, &uiRead) == FAT_SUCCESS) && (uiRead == uiSize);
	cFile.Close();
	if (!bRead)
	{
		return 0;
	}
	psPart = &psBlock->asParts[uiPart];
	psPart->uiAddress = uiAddress;
	psPart->uiOffset = uiOffset;
	psPart->uiSize = uiSize;
	return uiOffset + uiSize;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, with the card mounted and before the maths tables are loaded
// (KernalProcessors.h): on Mainboard Full, puts OS.SYS and OS2.SYS from
// the card in the boot block at the tables' first bank, releases MPU1 and
// MPU2, and waits up to KERNAL_SATELLITE_TIMEOUT for each to say it is up.
// One that doesn't is held in reset again (it may not be fitted).  The
// status's uiProcessors says which are up.
//
//////////////////////////////////////////////////////////////////////////
void KernalStartSatellites(void)
{
	SKernalBootBlock*	psBlock;
	uint32				uiOffset;
	uint16				uiStart;
	uint8				uiHeld;
	uint8				i;

	gsKernalStatus.uiProcessors = 1;
	if (!KernalIsMainboardFull())
	{
		return;
	}
	for (i = 1; i < KERNAL_NUM_TABLE_BANKS; i++)
	{
		if (gauiKernalTableBanks[i] != gauiKernalTableBanks[0] + i)
		{
			return;
		}
	}

	psBlock = (SKernalBootBlock*)((uint32)gauiKernalTableBanks[0] << 16);
	psBlock->uiMagic = 0;
	uiOffset = KernalReadBootPart(psBlock, 0, KERNAL_OS_FILE, KERNAL_OS_ADDRESS, KERNAL_BOOT_BLOCK_HEADER, KERNAL_OS_MAX_SIZE);
	if (uiOffset != 0)
	{
		uiOffset = KernalReadBootPart(psBlock, 1, KERNAL_LATE_FILE, KERNAL_LATE_START, uiOffset, KERNAL_LATE_END - KERNAL_LATE_START);
	}
	if (uiOffset == 0)
	{
		return;
	}
	psBlock->uiNumParts = KERNAL_BOOT_BLOCK_PARTS;
	for (i = 0; i < KERNAL_MAX_PROCESSORS; i++)
	{
		psBlock->auiUp[i] = 0;
	}
	psBlock->uiSum = KernalBootBlockSum(psBlock);
	psBlock->uiMagic = KERNAL_BOOT_BLOCK_MAGIC;

	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] = KERNAL_PROCESSOR_NO_MPU3;
	uiStart = (uint16)guiKernalTicks;
	while ((uint16)((uint16)guiKernalTicks - uiStart) < KERNAL_SATELLITE_TIMEOUT)
	{
		if (psBlock->auiUp[1] && psBlock->auiUp[2])
		{
			break;
		}
	}

	uiHeld = KERNAL_PROCESSOR_NO_MPU3;
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		if (psBlock->auiUp[i])
		{
			gsKernalStatus.uiProcessors |= (uint16)(1 << i);
		}
		else
		{
			uiHeld |= (uint8)(1 << (i - 1));
		}
	}
	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] = uiHeld;
	psBlock->uiMagic = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite's kernal (MPU1 or MPU2), from main: its boot loader copied
// OS.SYS and OS2.SYS from MPU0's boot block.  Finds its own boards and
// starts its NMI timer, says it is up in the boot block and waits for
// work.  It has no SD card or main memory of its own to set up.
//
//////////////////////////////////////////////////////////////////////////
void KernalSatellite(void)
{
	SKernalBootBlock*	psBlock;
	uint16				uiSlot;

	memset(&gsKernalStatus, 0, sizeof(SKernalStatus));
	gsKernalStatus.uiState = KERNAL_STATE_STARTING;
	gcMallocators.InitSystem();
	gcConstructors.Init();

	KernalScanDevices();
	for (uiSlot = 0; uiSlot < KERNAL_NUM_DEVICE_SLOTS; uiSlot++)
	{
		if (gasKernalDevices[uiSlot].uiState == KERNAL_DEVICE_PRESENT)
		{
			gsKernalStatus.uiDevices |= (uint32)1 << uiSlot;
		}
		else if (gasKernalDevices[uiSlot].uiState != KERNAL_DEVICE_NONE)
		{
			gsKernalStatus.uiBadDevices |= (uint32)1 << uiSlot;
		}
	}
	gsKernalStatus.uiState = KERNAL_STATE_DEVICES_SCANNED;
	KernalInitInterrupts();

	psBlock = KernalFindBootBlock(false);
	if (psBlock)
	{
		psBlock->auiUp[KernalProcessorNumber()] = 1;
	}
	gsKernalStatus.uiState = KERNAL_STATE_SATELLITE;
}

#include <string.h>
#include "BaseLib/FatFile.h"
#include "BaseLib/FatVolume.h"
#include "KernalInterrupts.h"
#include "Kernal.h"
#include "KernalStartUp.h"
#include "KernalProcessors.h"


//OS.SYS's first page: bank 0's stubs and vectors, copied to KERNAL_OS_ADDRESS last.
#define BOOT_FIRST_PAGE_SIZE	0x100
#define BOOT_JML				0x5C		//OS.SYS's first byte: ResetStub's jml to its start up.
#define BOOT_OS_BANKS_ADDRESS	0x010000	//The rest of OS.SYS, from bank 1.


typedef void	(*BootEntry)(void);


static uint8	gauiBootFirstPage[BOOT_FIRST_PAGE_SIZE];


//////////////////////////////////////////////////////////////////////////
//
// The boot loader only reads.  The FAT assembly's ways into the write
// path (BaseLib's FAT_WRITE_ENTRY: creating a file as it is opened,
// freeing an overwritten one's clusters, flushing a written one as it is
// closed) are these, which refuse, so BaseLib's compiled write path isn't
// linked: a library's object is linked only for a name nothing else
// defines (Kernal/SeldomCodePlan.txt D4).  Linking it for another name
// would define these twice, and fail.
//
//////////////////////////////////////////////////////////////////////////
EFatCode CFatVolume::CreateFATEntry(SFatRawDirectoryEntry* psParentDirectory, const char* szName, uint8 uiAttributes, uint32 uiEntryCluster, SFatDirectoryEntry* psNewEntry) noexcept
{
	return FAT_FEATURE_NOT_SUPPORTED;
}


EFatCode CFatVolume::FreeDirectoryEntry(SFatDirectoryEntry* psEntry) noexcept
{
	return FAT_FEATURE_NOT_SUPPORTED;
}


EFatCode CFatFile::Flush(void) noexcept
{
	return FAT_FEATURE_NOT_SUPPORTED;
}


//////////////////////////////////////////////////////////////////////////
//
// Reads \OS\OS.SYS: its first page into gauiBootFirstPage and the rest
// to bank 1 onwards, where nothing of the boot loader is.  Returns 0, or
// KERNAL_OS_* for what was wrong with it.
//
//////////////////////////////////////////////////////////////////////////
static uint16 BootReadOS(void)
{
	CFatFile	cFile;
	uint32		uiSize;
	lsize		uiRead;
	bool		bRead;

	cFile.Init(&gcKernalVolume);
	if (cFile.Open(KERNAL_OS_FILE, FAT_FILE_ACCESS_READ) != FAT_SUCCESS)
	{
		return KERNAL_OS_NOT_FOUND;
	}
	uiSize = cFile.Size();
	if ((uiSize <= BOOT_FIRST_PAGE_SIZE) || (uiSize > KERNAL_OS_MAX_SIZE))
	{
		cFile.Close();
		return KERNAL_OS_BAD_SIZE;
	}

	uiRead = 0;
	bRead = (cFile.Read(gauiBootFirstPage, BOOT_FIRST_PAGE_SIZE, &uiRead) == FAT_SUCCESS) && (uiRead == BOOT_FIRST_PAGE_SIZE);
	if (bRead)
	{
		uiRead = 0;
		bRead = (cFile.Read((uint8*)BOOT_OS_BANKS_ADDRESS, uiSize - BOOT_FIRST_PAGE_SIZE, &uiRead) == FAT_SUCCESS) && (uiRead == uiSize - BOOT_FIRST_PAGE_SIZE);
	}
	cFile.Close();
	if (!bRead)
	{
		return KERNAL_OS_READ_FAILED;
	}
	if (gauiBootFirstPage[0] != BOOT_JML)
	{
		return KERNAL_OS_BAD_ENTRY;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite's boot (MPU1 or MPU2 on Mainboard Full): MPU0 has left
// OS.SYS and OS2.SYS in main memory as the boot block
// (KernalProcessors.h) and released it.  Copies OS.SYS's banks and
// OS2.SYS to where they run and OS.SYS's first page into
// gauiBootFirstPage, for main to put in place.  KERNAL_OS_SUCCESS, or
// KERNAL_OS_NO_BOOT_BLOCK, or KERNAL_OS_BAD_SIZE if a part isn't where
// it runs.
//
//////////////////////////////////////////////////////////////////////////
static uint16 BootFromMainMemory(void)
{
	SKernalBootBlock*	psBlock;
	SKernalBootPart*	psOS;
	SKernalBootPart*	psLate;
	uint8*				puiBlock;

	psBlock = KernalFindBootBlock(true);
	if (!psBlock)
	{
		return KERNAL_OS_NO_BOOT_BLOCK;
	}
	psOS = &psBlock->asParts[0];
	psLate = &psBlock->asParts[1];
	if ((psOS->uiAddress != KERNAL_OS_ADDRESS) || (psOS->uiSize <= BOOT_FIRST_PAGE_SIZE) || (psOS->uiSize > KERNAL_OS_MAX_SIZE) ||
		(psLate->uiAddress != KERNAL_LATE_START) || (psLate->uiSize > KERNAL_LATE_END - KERNAL_LATE_START))
	{
		return KERNAL_OS_BAD_SIZE;
	}
	puiBlock = (uint8*)psBlock;
	memcpy(gauiBootFirstPage, &puiBlock[psOS->uiOffset], BOOT_FIRST_PAGE_SIZE);
	if (gauiBootFirstPage[0] != BOOT_JML)
	{
		return KERNAL_OS_BAD_ENTRY;
	}
	memcpy32((void*)BOOT_OS_BANKS_ADDRESS, &puiBlock[psOS->uiOffset + BOOT_FIRST_PAGE_SIZE], psOS->uiSize - BOOT_FIRST_PAGE_SIZE);
	memcpy32((void*)KERNAL_LATE_START, &puiBlock[psLate->uiOffset], psLate->uiSize);
	return KERNAL_OS_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The boot loader's main, from the start up (BootStart.asm) in MPU RAM
// banks 4 and 5: native, in kernel mode, with interrupts disabled.  Brings
// up the devices and the SD card as the kernal does (KernalStartUp), reads
// OS.SYS into MPU RAM and jumps to it with every board back in reset and
// interrupts stopped.  Returns (to idle) if there is no card, volume or
// OS, the status saying why.  A satellite (MPU1 or MPU2) brings up
// nothing: it copies OS.SYS and OS2.SYS from MPU0's boot block
// (BootFromMainMemory) and jumps.
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	uint16	uiResult;

	if (KernalProcessorNumber() != 0)
	{
		memset(&gsKernalStatus, 0, sizeof(SKernalStatus));
		gsKernalStatus.uiState = KERNAL_STATE_STARTING;
		uiResult = BootFromMainMemory();
		if (uiResult != KERNAL_OS_SUCCESS)
		{
			gsKernalStatus.uiBootResult = uiResult;
			gsKernalStatus.uiState = KERNAL_STATE_NO_OS;
			return 1;
		}
		KernalStopInterrupts();
		gsKernalStatus.uiState = KERNAL_STATE_OS_STARTED;
		memcpy((void*)KERNAL_OS_ADDRESS, gauiBootFirstPage, BOOT_FIRST_PAGE_SIZE);
		((BootEntry)KERNAL_OS_ADDRESS)();
		return 0;
	}
	if (!KernalStartUp())
	{
		return 1;
	}
	uiResult = BootReadOS();
	if (uiResult != 0)
	{
		gsKernalStatus.uiBootResult = uiResult;
		gsKernalStatus.uiState = KERNAL_STATE_NO_OS;
		return 1;
	}

	//Nothing may interrupt once the vectors start to change: then OS.SYS is all in place.
	KernalStopDrivers();
	KernalStopInterrupts();
	gsKernalStatus.uiState = KERNAL_STATE_OS_STARTED;
	memcpy((void*)KERNAL_OS_ADDRESS, gauiBootFirstPage, BOOT_FIRST_PAGE_SIZE);
	((BootEntry)KERNAL_OS_ADDRESS)();
	return 0;
}

#include <string.h>
#include "BaseLib/StringHelper.h"
#include "BaseLib/FatFile.h"
#include "BaseLib/BankMallocator.h"
#include "User/HCP65User.h"
#include "KernalProcessors.h"
#include "KernalFiles.h"
#include "KernalMemory.h"
#include "KernalProcess.h"
#include "KernalStartUp.h"
#include "KernalVolumes.h"
#include "KernalSystemCalls.h"
#include "KernalScheduler.h"


#define KERNAL_SYSTEM_CALL_RESULT	16		//SKernalSystemCall's uiResult.
#define KERNAL_SYSTEM_PATH_LENGTH	261		//The longest path a system call takes: FAT_MAX_PATH and its end.
#define KERNAL_SYSTEM_COPY_SIZE		512		//What a file write moves from the process at a time.


//Libc65's heap: the kernal's, MPU RAM's bank 6.
extern CBankMallocator	gcHeap;


static uint8	gauiKernalSystemBuffer[KERNAL_SYSTEM_COPY_SIZE];
static char		gszKernalSystemPath[KERNAL_SYSTEM_PATH_LENGTH];		//The call's path: not on the kernal's stack.
static bool		gbKernalMathTablesLoaded;		//Since the kernal started: they stay, mapped in every process.


//////////////////////////////////////////////////////////////////////////
//
// The uiIndex'th entry of the directory szPath (without "." and ".."), to
// the running process's memory at uiAddress.  KERNAL_RESULT_END after the
// last; KERNAL_RESULT_NOT_FOUND if it isn't a directory.  The system
// card's root lists the cards after its own entries, each a directory,
// and hides an entry with a listed card's name; listing doesn't mount
// them (KernalVolumes.cpp's KernalCardListed).
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalDirectoryCall(const char* szPath, uint16 uiIndex, uint32 uiAddress)
{
	static SKernalDirectoryEntry	sEntry;		//Not on the kernal's stack.
	SFatFileSystemQuery		sQuery;
	SFatDirectoryEntry*		psEntry;
	EFatCode				eResult;
	uint16					uiResult;
	const char*				szName;
	CFatVolume*				pcVolume;
	bool					bRoot;

	pcVolume = KernalPathVolume(&szPath);
	if (!pcVolume)
	{
		return KERNAL_RESULT_NOT_FOUND;
	}
	bRoot = (pcVolume == &gcKernalVolume) && (StringCompare(szPath, "\\") == 0);
	sQuery.Init();
	uiResult = KERNAL_RESULT_NOT_FOUND;
	eResult = pcVolume->FindFirstFATEntry((char*)szPath, 0, &psEntry, &sQuery);
	while (eResult == FAT_SUCCESS)
	{
		szName = (const char*)psEntry->szName;
		if (szName[0] == '\0')
		{
			uiResult = KERNAL_RESULT_END;
			break;
		}
		if ((StringCompare(szName, ".") != 0) && (StringCompare(szName, "..") != 0) && !(psEntry->uiAttributes & FAT_ATTR_VOLUME_ID) &&
			!(bRoot && KernalIsListedCardName(szName)))
		{
			if (uiIndex == 0)
			{
				memset(&sEntry, 0, sizeof(SKernalDirectoryEntry));
				strncpy(sEntry.szName, szName, KERNAL_FILE_NAME_LENGTH - 1);
				sEntry.uiAttributes = psEntry->uiAttributes;
				sEntry.uiSize = psEntry->uiSize;
				sEntry.uiCreateDate = psEntry->sRaw.uEntry.sFatRawCommon.uiCreateDate;
				sEntry.uiCreateTime = psEntry->sRaw.uEntry.sFatRawCommon.uiCreateTime;
				sEntry.uiModifyDate = psEntry->sRaw.uEntry.sFatRawCommon.uiModifyDate;
				sEntry.uiModifyTime = psEntry->sRaw.uEntry.sFatRawCommon.uiModifyTime;
				uiResult = KernalCopyToUser(uiAddress, (uint8*)&sEntry, sizeof(SKernalDirectoryEntry)) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_ADDRESS;
				break;
			}
			uiIndex--;
		}
		eResult = pcVolume->FindNextFATEntry(&psEntry, &sQuery);
	}
	sQuery.Kill(pcVolume->GetSectorCache());

	if (bRoot && (uiResult == KERNAL_RESULT_END))
	{
		memset(&sEntry, 0, sizeof(SKernalDirectoryEntry));
		uiResult = KernalCardDirectoryEntry(uiIndex, sEntry.szName);
		if (uiResult == KERNAL_RESULT_SUCCESS)
		{
			sEntry.uiAttributes = KERNAL_FILE_DIRECTORY;
			uiResult = KernalCopyToUser(uiAddress, (uint8*)&sEntry, sizeof(SKernalDirectoryEntry)) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_ADDRESS;
		}
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The file szPath made (or emptied) and given the running process's
// uiLength bytes at uiAddress.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalFileWriteCall(const char* szPath, uint32 uiAddress, uint32 uiLength)
{
	CFatFile	cFile;
	EFatCode	eResult;
	uint32		uiChunk;
	uint16		uiResult;

	eResult = KernalOpenPath(&cFile, szPath, FAT_FILE_ACCESS_WRITE | FAT_FILE_ACCESS_CREATE_OR_OVERWRITE);
	if (eResult != FAT_SUCCESS)
	{
		return KernalOpenResult(eResult, KERNAL_RESULT_NOT_FOUND);
	}
	uiResult = KERNAL_RESULT_SUCCESS;
	while (uiLength > 0)
	{
		uiChunk = (uiLength < KERNAL_SYSTEM_COPY_SIZE) ? uiLength : KERNAL_SYSTEM_COPY_SIZE;
		if (!KernalCopyFromUser(gauiKernalSystemBuffer, uiAddress, uiChunk))
		{
			uiResult = KERNAL_RESULT_BAD_ADDRESS;
			break;
		}
		if (cFile.Write(gauiKernalSystemBuffer, uiChunk) != FAT_SUCCESS)
		{
			uiResult = KERNAL_RESULT_BAD_FILE;
			break;
		}
		uiAddress += uiChunk;
		uiLength -= uiChunk;
	}
	if (cFile.Close() != FAT_SUCCESS)
	{
		uiResult = KERNAL_RESULT_BAD_FILE;
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// uiSize bytes of the file at szPath from uiOffset into the maths
// tables' banks from gauiKernalTableBanks[uiFirstBank], at their kernel
// addresses (the banks needn't be next to each other), so no process is
// needed.  A KERNAL_RESULT_*.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalReadFileToTables(const char* szPath, uint32 uiOffset, uint16 uiFirstBank, uint32 uiSize)
{
	CFatFile	cFile;
	uint8*		puiDest;
	uint32		uiDone;
	lsize		uiRead;
	uint16		uiResult;

	if (KernalOpenOn(&cFile, &gcKernalVolume, szPath, FAT_FILE_ACCESS_READ) != FAT_SUCCESS)
	{
		return KERNAL_RESULT_NOT_FOUND;
	}
	uiResult = KERNAL_RESULT_SUCCESS;
	if ((cFile.Size() < uiOffset + uiSize) || (cFile.Seek(uiOffset, FAT_SEEK_START) != FAT_SUCCESS))
	{
		uiResult = KERNAL_RESULT_BAD_FILE;
	}
	for (uiDone = 0; (uiResult == KERNAL_RESULT_SUCCESS) && (uiDone < uiSize); uiDone += 0x8000)
	{
		//Half a bank at a time: size_t is 16 bits.
		puiDest = (uint8*)(((uint32)gauiKernalTableBanks[uiFirstBank + (uint16)(uiDone >> 16)] << 16) + (uiDone & 0xFFFF));
		if ((cFile.Read(puiDest, 0x8000, &uiRead) != FAT_SUCCESS) || (uiRead != 0x8000))
		{
			uiResult = KERNAL_RESULT_BAD_FILE;
		}
	}
	cFile.Close();
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The maths tables (HCP65User.h's KERNAL_MATH_*), from the SD card into
// main memory where every process has them, unless they were loaded
// since the kernal started: a program built with them asks at its start
// (UserStart), and so does INIT.  Read straight into their banks
// (gauiKernalTableBanks), which every process maps at $FB0000, so it
// needs no process: the kernal or a driver can ask (KernalCopyMathTables).
// A seldom entry (Kernal.h).
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE uint16 KernalMathTablesCall(void)
{
	uint16	uiResult;

	if (gbKernalMathTablesLoaded)
	{
		return KERNAL_RESULT_SUCCESS;
	}

	//A satellite's are MPU0's banks, which MPU0 loads (C13).
	if (KernalProcessorNumber() != 0)
	{
		uiResult = KernalAskForTables();
		gbKernalMathTablesLoaded = (uiResult == KERNAL_RESULT_SUCCESS);
		return uiResult;
	}
	uiResult = KernalReadFileToTables(KERNAL_MATH_MULT_PATH, 0, (uint16)((KERNAL_MATH_MULT_ADDRESS >> 16) - KERNAL_TABLES_USER_BANK), KERNAL_MATH_MULT_SIZE);
	if (uiResult == KERNAL_RESULT_SUCCESS)
	{
		uiResult = KernalReadFileToTables(KERNAL_MATH_INVERT_PATH, KERNAL_MATH_INVERT_OFFSET, (uint16)((KERNAL_MATH_INVERT_ADDRESS >> 16) - KERNAL_TABLES_USER_BANK), KERNAL_MATH_INVERT_SIZE);
	}
	gbKernalMathTablesLoaded = (uiResult == KERNAL_RESULT_SUCCESS);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The maths tables loaded (KernalMathTablesCall, which needs no process),
// on the file stack, from anywhere in the kernal: MPU0 does it for a
// satellite.  And copied to puiDest (KERNAL_NUM_TABLE_BANKS banks, as a
// process sees them from $FB0000), loaded from the card first if they
// weren't.  The Coprocessor Board's driver gives a coprocessor
// program that uses them its own copy.  A KERNAL_RESULT_*.
//
//////////////////////////////////////////////////////////////////////////
static uint16	guiKernalTablesResult;		//KernalCopyMathTables's, from KernalMathTablesJob.


static void KernalMathTablesJob(void)
{
	guiKernalTablesResult = KernalMathTablesCall();
}


uint16 KernalLoadMathTables(void)
{
	KernalOnFileStack(KernalMathTablesJob);
	return guiKernalTablesResult;
}


uint16 KernalCopyMathTables(uint8* puiDest)
{
	const uint8*	puiSource;
	uint16			uiResult;
	uint16			i;
	uint16			j;

	//Inside the driver's device call: the tables are read from the card on the file stack (KernalOnFileStack).
	uiResult = KernalLoadMathTables();
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		return uiResult;
	}
	for (i = 0; i < KERNAL_NUM_TABLE_BANKS; i++)
	{
		puiSource = (const uint8*)((uint32)gauiKernalTableBanks[i] << 16);
		for (j = 0; j < 2; j++)
		{
			memcpy(puiDest, puiSource, 0x8000);
			puiDest += 0x8000;
			puiSource += 0x8000;
		}
	}
	return KERNAL_RESULT_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's memory: main memory's banks, and its heap.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalMemoryCall(uint32 uiAddress)
{
	SKernalMemoryInfo	sInfo;

	memset(&sInfo, 0, sizeof(SKernalMemoryInfo));
	sInfo.uiMainBanks = KernalNumMainBanks();
	KernalCountProcessBanks(&sInfo.uiProcessBanks, &sInfo.uiFreeBanks);
	sInfo.uiHeapSize = KERNAL_MPU_HEAP_END - KERNAL_MPU_HEAP_START;
	sInfo.uiHeapUsed = (uint32)gcHeap.AllocatedBytes();
	sInfo.uiLowBanks = guiKernalLowBanks;
	sInfo.uiFreeLowBanks = guiKernalFreeLowBanks;
	return KernalCopyToUser(uiAddress, (uint8*)&sInfo, sizeof(SKernalMemoryInfo)) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_ADDRESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The rarely made system calls: listing a directory, deleting a file,
// making a directory, the memory listing, unmounting a card, a volume's
// details and formatting a card.  Seldom code.
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE uint16 KernalSeldomSystemCall(SKernalSystemCall* psCall, const char* szPath)
{
	uint16		uiResult;
	EFatCode	eResult;
	CFatVolume*	pcVolume;

	switch (psCall->uiCall)
	{
	case KERNAL_SYSTEM_CALL_DIRECTORY:
		return KernalDirectoryCall(szPath, psCall->uiIndex, psCall->uiAddress);

	case KERNAL_SYSTEM_CALL_FILE_DELETE:
		pcVolume = KernalPathVolume(&szPath);
		if (!pcVolume)
		{
			return KERNAL_RESULT_NOT_FOUND;
		}
		if (KernalPathInUse(pcVolume, szPath))
		{
			return KERNAL_RESULT_IN_USE;		//Its clusters would be another file's while its handle writes them.
		}
		eResult = pcVolume->Delete(szPath);
		if (eResult == FAT_SUCCESS)
		{
			uiResult = KERNAL_RESULT_SUCCESS;
		}
		else if (eResult == FAT_NOT_A_FILE)
		{
			uiResult = KERNAL_RESULT_BAD_FILE;		//A directory: KernalRemoveDirectory removes it.
		}
		else
		{
			uiResult = KERNAL_RESULT_NOT_FOUND;
		}
		pcVolume->Flush();
		return uiResult;

	case KERNAL_SYSTEM_CALL_MAKE_DIRECTORY:
		pcVolume = KernalPathVolume(&szPath);
		if (!pcVolume)
		{
			return KERNAL_RESULT_NOT_FOUND;
		}
		uiResult = (pcVolume->CreateDirectory(szPath) == FAT_SUCCESS) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_FILE;
		pcVolume->Flush();
		return uiResult;

	case KERNAL_SYSTEM_CALL_UNMOUNT:
		return KernalUnmountCall(szPath);

	case KERNAL_SYSTEM_CALL_VOLUME:
		return KernalVolumeCall(szPath, psCall->uiIndex, psCall->uiAddress);

	case KERNAL_SYSTEM_CALL_FORMAT:
		uiResult = KernalFormatCall(szPath, psCall->uiAddress);
		KernalFlushVolumes();		//The new volume's root and info sector on the card.
		return uiResult;

	case KERNAL_SYSTEM_CALL_MEMORY:
		return KernalMemoryCall(psCall->uiAddress);
	}
	return KERNAL_RESULT_NOT_FOUND;
}


//////////////////////////////////////////////////////////////////////////
//
// The system call whose block is at uiAddress in the running process's
// memory (HCP65User.h's KERNAL_SYSTEM_CALL_*).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE uint16 KernalCallSystem(uint32 uiAddress)
{
	SKernalSystemCall	sCall;
	char*				szPath;
	uint16				uiResult;

	if (!KernalCopyFromUser((uint8*)&sCall, uiAddress, sizeof(SKernalSystemCall)))
	{
		return KERNAL_RESULT_BAD_ADDRESS;
	}
	szPath = gszKernalSystemPath;
	szPath[0] = '\0';
	if (sCall.uiPath && !KernalUserString(sCall.uiPath, szPath, KERNAL_SYSTEM_PATH_LENGTH))
	{
		return KERNAL_RESULT_BAD_ADDRESS;
	}

	switch (sCall.uiCall)
	{
	case KERNAL_SYSTEM_CALL_FILE_WRITE:
		uiResult = KernalFileWriteCall(szPath, sCall.uiAddress, sCall.uiLength);
		KernalFlushVolumes();		//The directory and FAT on the card, not only in the volume's sector cache.
		return uiResult;

	case KERNAL_SYSTEM_CALL_MAP_BANKS:
		return KernalMapHeapBanks(sCall.uiAddress, sCall.uiIndex);

	case KERNAL_SYSTEM_CALL_UNMAP_BANKS:
		return KernalUnmapHeapBanks(sCall.uiAddress, sCall.uiIndex);

	case KERNAL_SYSTEM_CALL_MATH_TABLES:
		return KernalMathTablesCall();

	case KERNAL_SYSTEM_CALL_SHARE:
		uiResult = KernalShareBanks(sCall.uiAddress, sCall.uiIndex, (uint8*)&sCall.uiResult);
		if ((uiResult == KERNAL_RESULT_SUCCESS) && !KernalCopyToUser(uiAddress + KERNAL_SYSTEM_CALL_RESULT, (uint8*)&sCall.uiResult, 1))
		{
			uiResult = KERNAL_RESULT_BAD_ADDRESS;
		}
		return uiResult;

	case KERNAL_SYSTEM_CALL_MAP_SHARED:
		return KernalMapShared((uint8)sCall.uiIndex, sCall.uiAddress);

	case KERNAL_SYSTEM_CALL_UNMAP_SHARED:
		return KernalUnmapShared(sCall.uiAddress);
	}
	return KernalSeldomSystemCall(&sCall, szPath);
}

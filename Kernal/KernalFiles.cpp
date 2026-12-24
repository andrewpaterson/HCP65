#include <string.h>
#include "BaseLib/StringHelper.h"
#include "BaseLib/FatFile.h"
#include "User/HCP65User.h"
#include "KernalMemory.h"
#include "KernalProcess.h"
#include "KernalScheduler.h"
#include "KernalStartUp.h"
#include "KernalVolumes.h"
#include "KernalFiles.h"


#define KERNAL_FILE_PATH_LENGTH		261		//FAT_MAX_PATH and its end.
#define KERNAL_FILE_ZEROS			256		//What Truncate lengthens a file by at a time.


struct SKernalOpenFile
{
	CFatFile*	pcFile;			//NULL while the slot is free.
	uint16		uiCaller;		//Whose it is (KernalCallerID): another processor's process's, when MPU0 runs its calls (C6).
	bool		bAppend;		//KERNAL_FILE_APPEND: each write goes at the end.
	uint32		uiPastEnd;		//Where a seek past the end put the position, 0 if it didn't: pcFile stays at its end,
							//and the next write fills the gap with zeros first (as C's files do).
};


static SKernalOpenFile	gasKernalFiles[KERNAL_MAX_OPEN_FILES];
static char				gszKernalFilePath[KERNAL_FILE_PATH_LENGTH];		//The calls' paths: not on the kernal's stack.
static char				gszKernalFileOther[KERNAL_FILE_PATH_LENGTH];
static uint8			gauiKernalZeros[KERNAL_FILE_ZEROS];


//////////////////////////////////////////////////////////////////////////
//
// The running process's open file uiHandle, or NULL.
//
//////////////////////////////////////////////////////////////////////////
static SKernalOpenFile* KernalGetFile(uint16 uiHandle)
{
	SKernalOpenFile*	psFile;

	if ((uiHandle == 0) || (uiHandle > KERNAL_MAX_OPEN_FILES))
	{
		return NULL;
	}
	psFile = &gasKernalFiles[uiHandle - 1];
	if (!psFile->pcFile || (psFile->uiCaller != KernalCallerID()))
	{
		return NULL;
	}
	return psFile;
}


//////////////////////////////////////////////////////////////////////////
//
// Closes psFile and gives its memory back.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalCloseFile(SKernalOpenFile* psFile)
{
	EFatCode	eResult;

	eResult = psFile->pcFile->Close();
	KernalMainFree(psFile->pcFile);
	psFile->pcFile = NULL;
	psFile->uiCaller = 0;
	return (eResult == FAT_SUCCESS) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_FILE;
}


//////////////////////////////////////////////////////////////////////////
//
// Opens gszKernalFilePath with HCP65User.h's KERNAL_FILE_* uiMode: the
// handle in *puiHandle.  Without KERNAL_FILE_WRITE the file is read only;
// KERNAL_FILE_TRUNCATE empties it as it opens (FAT's overwrite).
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalOpenFile(uint16 uiMode, uint16* puiHandle)
{
	SKernalOpenFile*	psFile;
	CFatFile*			pcFile;
	CFatVolume*			pcVolume;
	const char*			szPath;
	uint16				i;
	uint8				uiAccess;
	EFatCode			eResult;

	if (!(uiMode & (KERNAL_FILE_READ | KERNAL_FILE_WRITE)))
	{
		return KERNAL_RESULT_BAD_FILE;
	}
	psFile = NULL;
	for (i = 0; i < KERNAL_MAX_OPEN_FILES; i++)
	{
		if (!gasKernalFiles[i].pcFile)
		{
			psFile = &gasKernalFiles[i];
			break;
		}
	}
	if (!psFile)
	{
		return KERNAL_RESULT_NO_HANDLE;
	}

	szPath = gszKernalFilePath;
	pcVolume = KernalPathVolume(&szPath);
	if (!pcVolume)
	{
		return KERNAL_RESULT_NOT_FOUND;
	}
	pcFile = (CFatFile*)KernalMainMalloc(sizeof(CFatFile) + pcVolume->GetClusterSize(), true);
	if (!pcFile)
	{
		return KERNAL_RESULT_NO_MEMORY;
	}

	uiAccess = FAT_FILE_ACCESS_READ;
	if (uiMode & KERNAL_FILE_WRITE)
	{
		uiAccess = (uint8)(uiAccess | FAT_FILE_ACCESS_WRITE);
		if (uiMode & KERNAL_FILE_TRUNCATE)
		{
			uiAccess = (uint8)(uiAccess | FAT_FILE_ACCESS_OVERWRITE);
		}
	}
	if (uiMode & KERNAL_FILE_CREATE)
	{
		uiAccess = (uint8)(uiAccess | FAT_FILE_ACCESS_CREATE);
	}

	pcFile->Init(pcVolume);
	pcFile->SetCache((uint8*)pcFile + sizeof(CFatFile));
	eResult = KernalOpenUnused(pcFile, szPath, uiAccess);
	if (eResult != FAT_SUCCESS)
	{
		//Close gives back the cache Open set up.
		pcFile->Close();
		KernalMainFree(pcFile);
		return KernalOpenResult(eResult, (eResult == FAT_FILE_NOT_FOUND) ? KERNAL_RESULT_NOT_FOUND : KERNAL_RESULT_BAD_FILE);
	}

	psFile->pcFile = pcFile;
	psFile->uiCaller = KernalCallerID();
	psFile->bAppend = (uiMode & KERNAL_FILE_APPEND) != 0;
	psFile->uiPastEnd = 0;
	*puiHandle = (uint16)(psFile - gasKernalFiles + 1);
	return KERNAL_RESULT_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Lengthens pcFile with zeros to uiSize bytes, leaving it at its end.
//
//////////////////////////////////////////////////////////////////////////
static EFatCode KernalFillZeros(CFatFile* pcFile, uint32 uiSize)
{
	uint32		uiChunk;
	EFatCode	eResult;

	eResult = pcFile->Seek(0, FAT_SEEK_END);
	while ((eResult == FAT_SUCCESS) && (pcFile->Size() < uiSize))
	{
		uiChunk = uiSize - pcFile->Size();
		uiChunk = (uiChunk < KERNAL_FILE_ZEROS) ? uiChunk : KERNAL_FILE_ZEROS;
		eResult = pcFile->Write(gauiKernalZeros, uiChunk);
	}
	return eResult;
}


//////////////////////////////////////////////////////////////////////////
//
// psFile's position: past its end if a seek put it there.
//
//////////////////////////////////////////////////////////////////////////
static uint32 KernalTellFile(SKernalOpenFile* psFile)
{
	return psFile->uiPastEnd ? psFile->uiPastEnd : psFile->pcFile->Tell();
}


//////////////////////////////////////////////////////////////////////////
//
// Puts psFile's position at uiPosition: past its end, in uiPastEnd with
// the file at its end.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalPlaceFile(SKernalOpenFile* psFile, uint32 uiPosition)
{
	CFatFile*	pcFile;

	pcFile = psFile->pcFile;
	if (uiPosition > pcFile->Size())
	{
		psFile->uiPastEnd = uiPosition;
		uiPosition = pcFile->Size();
	}
	else
	{
		psFile->uiPastEnd = 0;
	}
	return (pcFile->Seek(uiPosition, FAT_SEEK_START) == FAT_SUCCESS) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_FILE;
}


//////////////////////////////////////////////////////////////////////////
//
// Up to uiLength bytes of psFile, from where it is, to the running
// process's memory at uiAddress; how many (fewer at the file's end) in
// *puiDone.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalReadFile(SKernalOpenFile* psFile, uint32 uiAddress, uint32 uiLength, uint32* puiDone)
{
	CFatFile*	pcFile;
	uint32		uiLeft;

	*puiDone = 0;
	if (psFile->uiPastEnd)
	{
		return KERNAL_RESULT_SUCCESS;
	}
	pcFile = psFile->pcFile;
	uiLeft = pcFile->Size() - pcFile->Tell();
	uiLength = (uiLength < uiLeft) ? uiLength : uiLeft;
	if (uiLength == 0)
	{
		return KERNAL_RESULT_SUCCESS;
	}
	if (KernalReadFatToUser(pcFile, uiAddress, uiLength) != KERNAL_PROCESS_NONE)
	{
		return KERNAL_RESULT_BAD_ADDRESS;
	}
	*puiDone = uiLength;
	return KERNAL_RESULT_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes of the running process's memory at uiAddress to psFile,
// straight from its banks, a bank's worth at a time (a low bank's through
// the bounce buffer); how many in *puiDone.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalWriteFile(SKernalOpenFile* psFile, uint32 uiAddress, uint32 uiLength, uint32* puiDone)
{
	uint8*	puiSource;
	uint32	uiInBank;

	*puiDone = 0;
	if (!(psFile->pcFile->GetAccessFlags() & FAT_FILE_ACCESS_WRITE))
	{
		return KERNAL_RESULT_BAD_FILE;
	}
	if (psFile->bAppend)
	{
		psFile->uiPastEnd = 0;
		if (psFile->pcFile->Seek(0, FAT_SEEK_END) != FAT_SUCCESS)
		{
			return KERNAL_RESULT_BAD_FILE;
		}
	}
	if (psFile->uiPastEnd && (uiLength > 0))
	{
		if (KernalFillZeros(psFile->pcFile, psFile->uiPastEnd) != FAT_SUCCESS)
		{
			return KERNAL_RESULT_BAD_FILE;
		}
		psFile->uiPastEnd = 0;
	}
	while (uiLength > 0)
	{
		puiSource = KernalUserPointer(uiAddress, &uiInBank);
		if (!puiSource)
		{
			puiSource = KernalUserLowToBounce(uiAddress, uiLength, &uiInBank);
			if (!puiSource)
			{
				return KERNAL_RESULT_BAD_ADDRESS;
			}
		}
		uiInBank = (uiInBank < uiLength) ? uiInBank : uiLength;
		if (psFile->pcFile->Write(puiSource, uiInBank) != FAT_SUCCESS)
		{
			return KERNAL_RESULT_BAD_FILE;
		}
		*puiDone += uiInBank;
		uiAddress += uiInBank;
		uiLength -= uiInBank;
	}
	return KERNAL_RESULT_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Moves psFile to uiOffset from uiOrigin (KERNAL_SEEK_*; signed but for
// KERNAL_SEEK_SET).  Past the end, the position is kept in uiPastEnd and
// the file stays at its end.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalSeekFile(SKernalOpenFile* psFile, uint32 uiOffset, uint32 uiOrigin)
{
	uint32		uiBase;

	if (uiOrigin == KERNAL_SEEK_SET)
	{
		return KernalPlaceFile(psFile, uiOffset);
	}
	else if (uiOrigin == KERNAL_SEEK_CURRENT)
	{
		uiBase = KernalTellFile(psFile);
	}
	else if (uiOrigin == KERNAL_SEEK_END)
	{
		uiBase = psFile->pcFile->Size();
	}
	else
	{
		return KERNAL_RESULT_BAD_FILE;
	}
	if (((int32)uiOffset < 0) && ((uint32)-(int32)uiOffset > uiBase))
	{
		return KERNAL_RESULT_BAD_FILE;		//Before the start.
	}
	if (((int32)uiOffset > 0) && (uiBase + uiOffset < uiBase))
	{
		return KERNAL_RESULT_BAD_FILE;		//Past 4GB, where the position would have wrapped.
	}
	return KernalPlaceFile(psFile, uiBase + uiOffset);
}


//////////////////////////////////////////////////////////////////////////
//
// Makes psFile uiSize bytes: cut, or lengthened with zeros.  The position
// stays, past the new end too.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalTruncateFile(SKernalOpenFile* psFile, uint32 uiSize)
{
	CFatFile*	pcFile;
	uint32		uiPosition;
	EFatCode	eResult;

	pcFile = psFile->pcFile;
	if (!(pcFile->GetAccessFlags() & FAT_FILE_ACCESS_WRITE))
	{
		return KERNAL_RESULT_BAD_FILE;
	}
	uiPosition = KernalTellFile(psFile);
	if (uiSize < pcFile->Size())
	{
		eResult = pcFile->Seek(uiSize, FAT_SEEK_START);
		if (eResult == FAT_SUCCESS)
		{
			eResult = pcFile->Truncate();
		}
	}
	else
	{
		eResult = KernalFillZeros(pcFile, uiSize);
	}
	if (eResult != FAT_SUCCESS)
	{
		return KERNAL_RESULT_BAD_FILE;
	}
	return KernalPlaceFile(psFile, uiPosition);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether gszKernalFilePath is a file or a directory (HCP65User.h's
// KERNAL_FIND_*), and a file's size.
//
//////////////////////////////////////////////////////////////////////////
static void KernalFindFile(uint16* puiFound, uint32* puiSize)
{
	SFatDirectoryEntry	sEntry;
	CFatVolume*			pcVolume;
	const char*			szPath;

	*puiFound = KERNAL_FIND_NONE;
	*puiSize = 0;
	szPath = gszKernalFilePath;
	pcVolume = KernalPathVolume(&szPath);
	if (!pcVolume)
	{
		return;
	}
	if (StringCompare(szPath, "\\") == 0)
	{
		*puiFound = KERNAL_FIND_DIRECTORY;
		return;
	}
	if ((pcVolume->GetFileEntry(szPath, &sEntry) != FAT_SUCCESS) || (sEntry.szName[0] == '\0'))
	{
		return;
	}
	if (sEntry.uiAttributes & FAT_ATTR_DIRECTORY)
	{
		*puiFound = KERNAL_FIND_DIRECTORY;
	}
	else
	{
		*puiFound = KERNAL_FIND_FILE;
		*puiSize = sEntry.uiSize;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Makes gszKernalFilePath an empty file (made if it isn't there).
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalTouchFile(void)
{
	CFatFile	cFile;
	EFatCode	eResult;

	eResult = KernalOpenPath(&cFile, gszKernalFilePath, FAT_FILE_ACCESS_WRITE | FAT_FILE_ACCESS_CREATE_OR_OVERWRITE);
	if (eResult != FAT_SUCCESS)
	{
		return KernalOpenResult(eResult, (eResult == FAT_FILE_NOT_FOUND) ? KERNAL_RESULT_NOT_FOUND : KERNAL_RESULT_BAD_FILE);
	}
	return (cFile.Close() == FAT_SUCCESS) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_FILE;
}


//////////////////////////////////////////////////////////////////////////
//
// The calls on an open file (HCP65User.h's KERNAL_FILE_CALL_CLOSE to
// KERNAL_FILE_CALL_FLUSH): their answers in psCall.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalHandleCall(SKernalFileCall* psCall)
{
	SKernalOpenFile*	psFile;

	psFile = KernalGetFile(psCall->uiHandle);
	if (!psFile)
	{
		return KERNAL_RESULT_BAD_HANDLE;
	}
	switch (psCall->uiCall)
	{
	case KERNAL_FILE_CALL_CLOSE:
		return KernalCloseFile(psFile);

	case KERNAL_FILE_CALL_READ:
		return KernalReadFile(psFile, psCall->uiAddress, psCall->uiLength, &psCall->uiResult);

	case KERNAL_FILE_CALL_WRITE:
		return KernalWriteFile(psFile, psCall->uiAddress, psCall->uiLength, &psCall->uiResult);

	case KERNAL_FILE_CALL_SEEK:
		return KernalSeekFile(psFile, psCall->uiOffset, psCall->uiLength);

	case KERNAL_FILE_CALL_TELL:
		psCall->uiResult = KernalTellFile(psFile);
		return KERNAL_RESULT_SUCCESS;

	case KERNAL_FILE_CALL_SIZE:
		psCall->uiResult = psFile->pcFile->Size();
		return KERNAL_RESULT_SUCCESS;

	case KERNAL_FILE_CALL_TRUNCATE:
		return KernalTruncateFile(psFile, psCall->uiOffset);

	case KERNAL_FILE_CALL_FLUSH:
		return (psFile->pcFile->Flush() == FAT_SUCCESS) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_FILE;
	}
	return KERNAL_RESULT_NOT_FOUND;
}


//////////////////////////////////////////////////////////////////////////
//
// The rarely made calls on gszKernalFilePath (rename, removing a
// directory, touch and find): their answers in psCall.  A rename from one
// card to another fails: FAT moves only within its volume.  Seldom code.
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE uint16 KernalSeldomFileCall(SKernalFileCall* psCall)
{
	uint16		uiFound;
	EFatCode	eResult;
	CFatVolume*	pcVolume;
	CFatVolume*	pcOtherVolume;
	const char*	szPath;
	const char*	szOther;

	switch (psCall->uiCall)
	{
	case KERNAL_FILE_CALL_RENAME:
		if (!KernalUserString(psCall->uiAddress, gszKernalFileOther, KERNAL_FILE_PATH_LENGTH))
		{
			return KERNAL_RESULT_BAD_ADDRESS;
		}
		szPath = gszKernalFilePath;
		szOther = gszKernalFileOther;
		pcVolume = KernalPathVolume(&szPath);
		pcOtherVolume = KernalPathVolume(&szOther);
		if (!pcVolume || (pcVolume != pcOtherVolume))
		{
			return KERNAL_RESULT_BAD_FILE;
		}
		if (KernalPathInUse(pcVolume, szPath))
		{
			return KERNAL_RESULT_IN_USE;		//Its handle writes its directory entry where it was.
		}
		return (pcVolume->Rename(szPath, szOther) == FAT_SUCCESS) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_FILE;

	case KERNAL_FILE_CALL_REMOVE_DIRECTORY:
		szPath = gszKernalFilePath;
		pcVolume = KernalPathVolume(&szPath);
		if (!pcVolume)
		{
			return KERNAL_RESULT_NOT_FOUND;
		}
		eResult = pcVolume->RemoveDirectory(szPath);
		if (eResult == FAT_DIRECTORY_NOT_EMPTY)
		{
			return KERNAL_RESULT_NOT_EMPTY;
		}
		if (eResult == FAT_NOT_A_DIRECTORY)
		{
			return KERNAL_RESULT_BAD_FILE;
		}
		return (eResult == FAT_SUCCESS) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_NOT_FOUND;

	case KERNAL_FILE_CALL_TOUCH:
		return KernalTouchFile();

	case KERNAL_FILE_CALL_FIND:
		KernalFindFile(&uiFound, &psCall->uiResult);
		psCall->uiHandle = uiFound;
		return KERNAL_RESULT_SUCCESS;
	}
	return KERNAL_RESULT_NOT_FOUND;
}


//////////////////////////////////////////////////////////////////////////
//
// The calls on a path (open and those after flush): their answers in
// psCall.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalPathCall(SKernalFileCall* psCall)
{
	const char*	szProgram;

	if (psCall->uiCall == KERNAL_FILE_CALL_PROGRAM_PATH)
	{
		szProgram = KernalProcessPath();
		if (strlen(szProgram) >= psCall->uiLength)
		{
			return KERNAL_RESULT_NO_MEMORY;
		}
		return KernalCopyToUser(psCall->uiPath, (const uint8*)szProgram, (uint32)strlen(szProgram) + 1) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_ADDRESS;
	}

	if (!KernalUserString(psCall->uiPath, gszKernalFilePath, KERNAL_FILE_PATH_LENGTH))
	{
		return KERNAL_RESULT_BAD_ADDRESS;
	}
	if (psCall->uiCall == KERNAL_FILE_CALL_OPEN)
	{
		return KernalOpenFile((uint16)psCall->uiLength, &psCall->uiHandle);
	}
	return KernalSeldomFileCall(psCall);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the file call uiCall may have changed the card's directories or
// FAT, which the volume keeps in its sector cache until it is flushed: the
// card is kept up to date after each (a write's clusters are a file's
// until it is flushed or closed).
//
//////////////////////////////////////////////////////////////////////////
static bool KernalFileCallChanges(uint16 uiCall)
{
	switch (uiCall)
	{
	case KERNAL_FILE_CALL_OPEN:
	case KERNAL_FILE_CALL_CLOSE:
	case KERNAL_FILE_CALL_TRUNCATE:
	case KERNAL_FILE_CALL_FLUSH:
	case KERNAL_FILE_CALL_RENAME:
	case KERNAL_FILE_CALL_REMOVE_DIRECTORY:
	case KERNAL_FILE_CALL_TOUCH:
		return true;
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The file call whose block is at uiAddress in the running process's
// memory; the block's answers are written back.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE uint16 KernalCallFile(uint32 uiAddress)
{
	SKernalFileCall	sCall;
	uint16			uiResult;

	if (!KernalCopyFromUser((uint8*)&sCall, uiAddress, sizeof(SKernalFileCall)))
	{
		return KERNAL_RESULT_BAD_ADDRESS;
	}
	sCall.uiResult = 0;
	if ((sCall.uiCall >= KERNAL_FILE_CALL_CLOSE) && (sCall.uiCall <= KERNAL_FILE_CALL_FLUSH))
	{
		uiResult = KernalHandleCall(&sCall);
	}
	else
	{
		uiResult = KernalPathCall(&sCall);
	}
	if (KernalFileCallChanges(sCall.uiCall))
	{
		KernalFlushVolumes();
	}
	if (!KernalCopyToUser(uiAddress, (const uint8*)&sCall, sizeof(SKernalFileCall)))
	{
		return KERNAL_RESULT_BAD_ADDRESS;
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Closes the files uiCaller (KernalCallerID) has open: it has ended.
//
//////////////////////////////////////////////////////////////////////////
void KernalCloseFiles(uint16 uiCaller)
{
	uint16	i;
	bool	bClosed;

	bClosed = false;
	for (i = 0; i < KERNAL_MAX_OPEN_FILES; i++)
	{
		if (gasKernalFiles[i].pcFile && (gasKernalFiles[i].uiCaller == uiCaller))
		{
			KernalCloseFile(&gasKernalFiles[i]);
			bClosed = true;
		}
	}
	if (bClosed)
	{
		KernalFlushVolumes();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a file on pcVolume is open (KernalUnmountCall refuses then).
//
//////////////////////////////////////////////////////////////////////////
bool KernalVolumeHasOpenFiles(CFatVolume* pcVolume)
{
	uint16	i;

	for (i = 0; i < KERNAL_MAX_OPEN_FILES; i++)
	{
		if (gasKernalFiles[i].pcFile && (gasKernalFiles[i].pcFile->GetVolume() == pcVolume))
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a program has the file whose directory entry on pcVolume is
// psEntry open for writing, or, if it is to be changed (bChange), open at
// all.  A file is known by where its directory entry is, whatever path it
// was opened by.
//
//////////////////////////////////////////////////////////////////////////
bool KernalFileInUse(CFatVolume* pcVolume, const SFatDirectoryEntry* psEntry, bool bChange)
{
	CFatFile*					pcFile;
	const SFatDirectoryEntry*	psOpen;
	uint16						i;

	for (i = 0; i < KERNAL_MAX_OPEN_FILES; i++)
	{
		pcFile = gasKernalFiles[i].pcFile;
		if (pcFile && (pcFile->GetVolume() == pcVolume))
		{
			psOpen = pcFile->GetDirectoryEntry();
			if ((psOpen->uiSectorAddress == psEntry->uiSectorAddress) && (psOpen->uiSectorOffset == psEntry->uiSectorOffset) &&
				(bChange || (pcFile->GetAccessFlags() & FAT_FILE_ACCESS_WRITE)))
			{
				return true;
			}
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a program has the file szPath on pcVolume open: it can't be
// deleted or renamed then.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE bool KernalPathInUse(CFatVolume* pcVolume, const char* szPath)
{
	SFatDirectoryEntry	sEntry;

	return (pcVolume->GetFileEntry(szPath, &sEntry) == FAT_SUCCESS) && (sEntry.szName[0] != '\0') && KernalFileInUse(pcVolume, &sEntry, true);
}

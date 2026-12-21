#include <string.h>
#include "HCP65User.h"


//////////////////////////////////////////////////////////////////////////
//
// A system call's block, cleared, for uiCall on the path szPath.
//
//////////////////////////////////////////////////////////////////////////
static void UserSystemCall(SKernalSystemCall* psCall, uint16 uiCall, const char* szPath)
{
	memset(psCall, 0, sizeof(SKernalSystemCall));
	psCall->uiCall = uiCall;
	psCall->uiPath = (uint32)szPath;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalDirectoryEntry(const char* szPath, uint16 uiIndex, SKernalDirectoryEntry* psEntry)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_DIRECTORY, szPath);
	sCall.uiIndex = uiIndex;
	sCall.uiAddress = (uint32)psEntry;
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileWrite(const char* szPath, const void* pvSource, uint32 uiSize)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_FILE_WRITE, szPath);
	sCall.uiAddress = (uint32)pvSource;
	sCall.uiLength = uiSize;
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileDelete(const char* szPath)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_FILE_DELETE, szPath);
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalMakeDirectory(const char* szPath)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_MAKE_DIRECTORY, szPath);
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalUnmount(const char* szPath)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_UNMOUNT, szPath);
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalVolumeInfo(const char* szPath, uint16 uiIndex, SKernalVolumeInfo* psInfo)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_VOLUME, szPath);
	sCall.uiIndex = uiIndex;
	sCall.uiAddress = (uint32)psInfo;
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFormat(const char* szPath, const char* szLabel)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_FORMAT, szPath);
	sCall.uiAddress = (uint32)szLabel;
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalMemoryInfo(SKernalMemoryInfo* psInfo)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_MEMORY, NULL);
	sCall.uiAddress = (uint32)psInfo;
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalMapBanks(void* pvBank, uint16 uiBanks)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_MAP_BANKS, NULL);
	sCall.uiIndex = uiBanks;
	sCall.uiAddress = (uint32)pvBank;
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalUnmapBanks(void* pvBank, uint16 uiBanks)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_UNMAP_BANKS, NULL);
	sCall.uiIndex = uiBanks;
	sCall.uiAddress = (uint32)pvBank;
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalShareBanks(void* pvBank, uint16 uiBanks, uint8* puiShared)
{
	SKernalSystemCall	sCall;
	uint16				uiResult;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_SHARE, NULL);
	sCall.uiIndex = uiBanks;
	sCall.uiAddress = (uint32)pvBank;
	uiResult = KernalSystemCall(&sCall);
	*puiShared = (uint8)sCall.uiResult;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalMapShared(uint8 uiShared, void* pvBank)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_MAP_SHARED, NULL);
	sCall.uiIndex = uiShared;
	sCall.uiAddress = (uint32)pvBank;
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalUnmapShared(void* pvBank)
{
	SKernalSystemCall	sCall;

	UserSystemCall(&sCall, KERNAL_SYSTEM_CALL_UNMAP_SHARED, NULL);
	sCall.uiAddress = (uint32)pvBank;
	return KernalSystemCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
// A file call's block, cleared, for uiCall on the file uiHandle.
//
//////////////////////////////////////////////////////////////////////////
static void UserFileCall(SKernalFileCall* psCall, uint16 uiCall, uint16 uiHandle)
{
	memset(psCall, 0, sizeof(SKernalFileCall));
	psCall->uiCall = uiCall;
	psCall->uiHandle = uiHandle;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileOpen(const char* szPath, uint16 uiMode, uint16* puiHandle)
{
	SKernalFileCall	sCall;
	uint16			uiResult;

	UserFileCall(&sCall, KERNAL_FILE_CALL_OPEN, 0);
	sCall.uiPath = (uint32)szPath;
	sCall.uiLength = uiMode;
	uiResult = KernalFileCall(&sCall);
	*puiHandle = (uiResult == KERNAL_RESULT_SUCCESS) ? sCall.uiHandle : 0;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileClose(uint16 uiHandle)
{
	SKernalFileCall	sCall;

	UserFileCall(&sCall, KERNAL_FILE_CALL_CLOSE, uiHandle);
	return KernalFileCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static uint16 UserFileMove(uint16 uiCall, uint16 uiHandle, uint32 uiAddress, uint32 uiLength, uint32* puiDone)
{
	SKernalFileCall	sCall;
	uint16			uiResult;

	UserFileCall(&sCall, uiCall, uiHandle);
	sCall.uiAddress = uiAddress;
	sCall.uiLength = uiLength;
	uiResult = KernalFileCall(&sCall);
	*puiDone = sCall.uiResult;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileReadHandle(uint16 uiHandle, void* pvDest, uint32 uiLength, uint32* puiDone)
{
	return UserFileMove(KERNAL_FILE_CALL_READ, uiHandle, (uint32)pvDest, uiLength, puiDone);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileWriteHandle(uint16 uiHandle, const void* pvSource, uint32 uiLength, uint32* puiDone)
{
	return UserFileMove(KERNAL_FILE_CALL_WRITE, uiHandle, (uint32)pvSource, uiLength, puiDone);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileSeek(uint16 uiHandle, uint32 uiOffset, uint16 uiOrigin)
{
	SKernalFileCall	sCall;

	UserFileCall(&sCall, KERNAL_FILE_CALL_SEEK, uiHandle);
	sCall.uiOffset = uiOffset;
	sCall.uiLength = uiOrigin;
	return KernalFileCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static uint16 UserFileValue(uint16 uiCall, uint16 uiHandle, uint32* puiValue)
{
	SKernalFileCall	sCall;
	uint16			uiResult;

	UserFileCall(&sCall, uiCall, uiHandle);
	uiResult = KernalFileCall(&sCall);
	*puiValue = sCall.uiResult;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileTell(uint16 uiHandle, uint32* puiPosition)
{
	return UserFileValue(KERNAL_FILE_CALL_TELL, uiHandle, puiPosition);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileGetSize(uint16 uiHandle, uint32* puiSize)
{
	return UserFileValue(KERNAL_FILE_CALL_SIZE, uiHandle, puiSize);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileTruncate(uint16 uiHandle, uint32 uiSize)
{
	SKernalFileCall	sCall;

	UserFileCall(&sCall, KERNAL_FILE_CALL_TRUNCATE, uiHandle);
	sCall.uiOffset = uiSize;
	return KernalFileCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileFlush(uint16 uiHandle)
{
	SKernalFileCall	sCall;

	UserFileCall(&sCall, KERNAL_FILE_CALL_FLUSH, uiHandle);
	return KernalFileCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileRename(const char* szOld, const char* szNew)
{
	SKernalFileCall	sCall;

	UserFileCall(&sCall, KERNAL_FILE_CALL_RENAME, 0);
	sCall.uiPath = (uint32)szOld;
	sCall.uiAddress = (uint32)szNew;
	return KernalFileCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static uint16 UserFilePathCall(uint16 uiCall, const char* szPath)
{
	SKernalFileCall	sCall;

	UserFileCall(&sCall, uiCall, 0);
	sCall.uiPath = (uint32)szPath;
	return KernalFileCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalRemoveDirectory(const char* szPath)
{
	return UserFilePathCall(KERNAL_FILE_CALL_REMOVE_DIRECTORY, szPath);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileTouch(const char* szPath)
{
	return UserFilePathCall(KERNAL_FILE_CALL_TOUCH, szPath);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalFileFind(const char* szPath, uint16* puiFound, uint32* puiSize)
{
	SKernalFileCall	sCall;
	uint16			uiResult;

	UserFileCall(&sCall, KERNAL_FILE_CALL_FIND, 0);
	sCall.uiPath = (uint32)szPath;
	uiResult = KernalFileCall(&sCall);
	*puiFound = sCall.uiHandle;
	*puiSize = sCall.uiResult;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalProgramPath(char* szDest, uint16 uiSize)
{
	SKernalFileCall	sCall;

	UserFileCall(&sCall, KERNAL_FILE_CALL_PROGRAM_PATH, 0);
	sCall.uiPath = (uint32)szDest;
	sCall.uiLength = uiSize;
	return KernalFileCall(&sCall);
}


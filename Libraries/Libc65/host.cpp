//The host file device for the 65C64, in C++ for the 65C64 generator.  The arguments are stored, then the
//command; the result is ready as soon as the command is stored.  Under the HCP65 kernal the files are the SD card's
//instead, through its file and system calls.
#include <string.h>
#include <host.h>
#include <libc65lock.h>


#define HOST_DEVICE			0x00FF0200
#define HOST_ARGUMENT_0		(*(volatile uint32_t*)(HOST_DEVICE + 0x00))
#define HOST_ARGUMENT_1		(*(volatile uint32_t*)(HOST_DEVICE + 0x04))
#define HOST_ARGUMENT_2		(*(volatile uint32_t*)(HOST_DEVICE + 0x08))
#define HOST_ARGUMENT_3		(*(volatile uint32_t*)(HOST_DEVICE + 0x0C))
#define HOST_RESULT			(*(volatile uint32_t*)(HOST_DEVICE + 0x10))
#define HOST_RESULT_HIGH	(*(volatile uint32_t*)(HOST_DEVICE + 0x14))
#define HOST_COMMAND		(*(volatile unsigned char*)(HOST_DEVICE + 0x18))

#define HOST_OPEN			1
#define HOST_CLOSE			2
#define HOST_READ_FILE		3
#define HOST_WRITE_FILE		4
#define HOST_SEEK			5
#define HOST_TELL			6
#define HOST_SIZE			7
#define HOST_TRUNCATE_FILE	8
#define HOST_FLUSH			9
#define HOST_DELETE			10
#define HOST_EXISTS			11
#define HOST_FILE_SIZE		12
#define HOST_MAKE_DIR		13
#define HOST_REMOVE_DIR		14
#define HOST_IS_DIRECTORY	15
#define HOST_TOUCH			16
#define HOST_CURRENT_DIR	17
#define HOST_FIND_FILE_CMD	18
#define HOST_RENAME			19


#if defined(__W65C816__)
//Under the HCP65 kernal (its heap block at 00FF:0300 has the HEAP marker, as stdio.cpp and stdlib.cpp read it) each
//call is the kernal's: its file calls (COP 16) for open files, renaming, removing a directory, touching and finding a
//path, and its system calls (COP 13, as the heap's) for deleting, making a directory and listing one.  The program's
//current directory is the folder its executable was run from (the user, 2026-12-03), kept here, as the kernal has
//none.  Paths are shown as BaseLib's FILE_SEPARATOR has them on the 65 ("/TESTBASE/Output"); a relative one is joined
//to the current directory, and the kernal is given it as FAT has it, "\TESTBASE\Output", with "." and ".." gone.
#define HOST_KERNAL_MARKER			(*(volatile uint32_t*)0x00FF0304)
#define HOST_KERNAL_HEAP_MARKER		0x50414548
#define HOST_PATH_LENGTH			261				//FAT_MAX_PATH and its end.

//HCP65User.h's SKernalFileCall, SKernalSystemCall, SKernalDirectoryEntry and their constants.
#define HOST_FILE_CALL_OPEN				0
#define HOST_FILE_CALL_CLOSE			1
#define HOST_FILE_CALL_READ				2
#define HOST_FILE_CALL_WRITE			3
#define HOST_FILE_CALL_SEEK				4
#define HOST_FILE_CALL_TELL				5
#define HOST_FILE_CALL_SIZE				6
#define HOST_FILE_CALL_TRUNCATE			7
#define HOST_FILE_CALL_FLUSH			8
#define HOST_FILE_CALL_RENAME			9
#define HOST_FILE_CALL_REMOVE_DIRECTORY	10
#define HOST_FILE_CALL_TOUCH			11
#define HOST_FILE_CALL_FIND				12
#define HOST_FILE_CALL_PROGRAM_PATH		13
#define HOST_SYSTEM_CALL_DIRECTORY		0
#define HOST_SYSTEM_CALL_FILE_DELETE	2
#define HOST_SYSTEM_CALL_MAKE_DIRECTORY	3
#define HOST_KERNAL_SUCCESS				0
#define HOST_KERNAL_NOT_FOUND			1
#define HOST_KERNAL_FIND_FILE			1
#define HOST_KERNAL_FIND_DIRECTORY		2
#define HOST_KERNAL_NAME_LENGTH			256
#define HOST_KERNAL_ATTRIBUTE_DIRECTORY	0x10

struct SHostFileCall
{
	uint16_t	uiCall;
	//noinspection LockConsistency: a call's is a local of the function making it.
	uint16_t	uiHandle;
	uint32_t	uiPath;
	//noinspection LockConsistency: as uiHandle.
	uint32_t	uiAddress;
	//noinspection LockConsistency: as uiHandle.
	uint32_t	uiLength;
	uint32_t	uiOffset;
	uint32_t	uiResult;
};

struct SHeapSystemCall
{
	//noinspection LockConsistency: a call's is a local of the function making it.
	uint16_t	uiCall;
	//noinspection LockConsistency: as uiCall.
	uint16_t	uiIndex;
	uint32_t	uiPath;
	//noinspection LockConsistency: as uiCall.
	uint32_t	uiAddress;
	uint32_t	uiLength;
	uint32_t	uiResult;
};

struct SHostDirectoryEntry
{
	char		szName[HOST_KERNAL_NAME_LENGTH];
	uint32_t	uiSize;
	uint8_t		uiAttributes;
	uint16_t	uiCreateDate;		//FAT's: the kernal writes the whole entry, so they are here though unread.
	uint16_t	uiCreateTime;
	uint16_t	uiModifyDate;
	uint16_t	uiModifyTime;
};

//stdlibW65C816.asm: COP 16, the kernal's file call, and COP 13, its system call.
extern "C" uint16_t	__HostFileCall(SHostFileCall* psCall) noexcept;
extern "C" uint16_t	__HeapSystemCall(SHeapSystemCall* psCall) noexcept;

static char		gszHostDirectory[HOST_PATH_LENGTH];		//"/TESTBASE"; "" until first wanted.
static char		gszHostPath[HOST_PATH_LENGTH];			//The calls' paths as the kernal wants them.
static char		gszHostOther[HOST_PATH_LENGTH];
LIBC65_LOCK_DECLARE(gsHostLock)		//The three paths' lock in a program with threads (libc65lock.h).


static bool IsKernal(void)
{
	return HOST_KERNAL_MARKER == HOST_KERNAL_HEAP_MARKER;
}


static uint16_t KernalFileCall(SHostFileCall* psCall, uint16_t uiCall, uint16_t uiHandle)
{
	psCall->uiCall = uiCall;
	psCall->uiHandle = uiHandle;
	return __HostFileCall(psCall);
}


//The folder the program was run from, "/" separated, once.
static const char* KernalDirectory(void)
{
	SHostFileCall	sCall;
	char*			pcLast;
	char*			pc;

	LIBC65_LOCK(gsHostLock);
	if (gszHostDirectory[0] == '\0')
	{
		memset(&sCall, 0, sizeof(SHostFileCall));
		sCall.uiPath = (uint32_t)gszHostDirectory;
		sCall.uiLength = HOST_PATH_LENGTH;
		pcLast = NULL;
		if (KernalFileCall(&sCall, HOST_FILE_CALL_PROGRAM_PATH, 0) == HOST_KERNAL_SUCCESS)
		{
			for (pc = gszHostDirectory; *pc != '\0'; pc++)
			{
				if ((*pc == '\\') || (*pc == '/'))
				{
					*pc = '/';
					pcLast = pc;
				}
			}
		}
		if (pcLast && (pcLast != gszHostDirectory))
		{
			*pcLast = '\0';
		}
		else
		{
			strcpy(gszHostDirectory, "/");
		}
	}
	return gszHostDirectory;
}


//Appends the part of szPart up to its end or a separator to szDest (of uiLength so far, which is the next one's start);
//"." and ".." change nothing and go up.  False if it doesn't fit.
static bool KernalPathPart(char* szDest, uint32_t* puiLength, const char* szPart, uint32_t uiPart)
{
	if ((uiPart == 0) || ((uiPart == 1) && (szPart[0] == '.')))
	{
		return true;
	}
	if ((uiPart == 2) && (szPart[0] == '.') && (szPart[1] == '.'))
	{
		while ((*puiLength > 0) && (szDest[*puiLength] != '\\'))
		{
			(*puiLength)--;
		}
		szDest[*puiLength] = '\0';
		return true;
	}
	if (*puiLength + 1 + uiPart + 1 > HOST_PATH_LENGTH)
	{
		return false;
	}
	szDest[(*puiLength)++] = '\\';
	memcpy(&szDest[*puiLength], szPart, uiPart);
	*puiLength += uiPart;
	szDest[*puiLength] = '\0';
	return true;
}


//Appends szPath's parts to szDest.
static bool KernalPathParts(char* szDest, uint32_t* puiLength, const char* szPath)
{
	uint32_t	uiPart;

	for (;;)
	{
		uiPart = 0;
		while ((szPath[uiPart] != '\0') && (szPath[uiPart] != '/') && (szPath[uiPart] != '\\'))
		{
			uiPart++;
		}
		if (!KernalPathPart(szDest, puiLength, szPath, uiPart))
		{
			return false;
		}
		if (szPath[uiPart] == '\0')
		{
			return true;
		}
		szPath += uiPart + 1;
	}
}


//szPath as the kernal wants it in szDest: "\" separated, from the card's root.
static bool KernalPath(const char* szPath, char* szDest)
{
	uint32_t	uiLength;

	uiLength = 0;
	szDest[0] = '\0';
	if ((szPath[0] != '/') && (szPath[0] != '\\'))
	{
		if (!KernalPathParts(szDest, &uiLength, KernalDirectory()))
		{
			return false;
		}
	}
	if (!KernalPathParts(szDest, &uiLength, szPath))
	{
		return false;
	}
	if (uiLength == 0)
	{
		strcpy(szDest, "\\");
	}
	return true;
}


static uint16_t KernalPathCall(uint16_t uiCall, const char* szPath, SHostFileCall* psCall)
{
	LIBC65_LOCK(gsHostLock);
	memset(psCall, 0, sizeof(SHostFileCall));
	if (!KernalPath(szPath, gszHostPath))
	{
		return 0xFFFF;
	}
	psCall->uiPath = (uint32_t)gszHostPath;
	return KernalFileCall(psCall, uiCall, 0);
}


static uint16_t KernalSystemCall(uint16_t uiCall, const char* szPath, uint16_t uiIndex, void* pvAddress)
{
	SHeapSystemCall	sCall;

	LIBC65_LOCK(gsHostLock);
	memset(&sCall, 0, sizeof(SHeapSystemCall));
	if (!KernalPath(szPath, gszHostPath))
	{
		return 0xFFFF;
	}
	sCall.uiCall = uiCall;
	sCall.uiIndex = uiIndex;
	sCall.uiPath = (uint32_t)gszHostPath;
	sCall.uiAddress = (uint32_t)pvAddress;
	return __HeapSystemCall(&sCall);
}


static uint32_t KernalHandleCall(uint16_t uiCall, int iHandle, uint32_t uiAddress, uint32_t uiLength, uint32_t uiOffset, bool* pbDone)
{
	SHostFileCall	sCall;

	memset(&sCall, 0, sizeof(SHostFileCall));
	sCall.uiAddress = uiAddress;
	sCall.uiLength = uiLength;
	sCall.uiOffset = uiOffset;
	*pbDone = (KernalFileCall(&sCall, uiCall, (uint16_t)iHandle) == HOST_KERNAL_SUCCESS);
	return sCall.uiResult;
}


//A call with nothing but the handle: 1 if it was done, 0 if not.
static int KernalHandleDone(uint16_t uiCall, int iHandle)
{
	bool	bDone;

	KernalHandleCall(uiCall, iHandle, 0, 0, 0, &bDone);
	return bDone ? 1 : 0;
}


//A call that says a position or a size: -1 if it can't.
static long long KernalHandlePosition(uint16_t uiCall, int iHandle)
{
	bool		bDone;
	uint32_t	uiResult;

	uiResult = KernalHandleCall(uiCall, iHandle, 0, 0, 0, &bDone);
	return bDone ? (long long)uiResult : -1;
}


//A read or a write: how many bytes were moved.
static uint32_t KernalHandleTransfer(uint16_t uiCall, int iHandle, uint32_t uiBuffer, uint32_t uiBytes)
{
	bool	bDone;

	return KernalHandleCall(uiCall, iHandle, uiBuffer, uiBytes, 0, &bDone);
}


//HOST_FIND_NONE, HOST_FIND_FILE or HOST_FIND_DIRECTORY, and a file's size in *puiSize.
static int KernalFind(const char* szPath, uint32_t* puiSize)
{
	SHostFileCall	sCall;

	*puiSize = 0;
	if (KernalPathCall(HOST_FILE_CALL_FIND, szPath, &sCall) != HOST_KERNAL_SUCCESS)
	{
		return HOST_FIND_NONE;
	}
	*puiSize = sCall.uiResult;
	return (sCall.uiHandle == HOST_KERNAL_FIND_DIRECTORY) ? HOST_FIND_DIRECTORY : (sCall.uiHandle == HOST_KERNAL_FIND_FILE) ? HOST_FIND_FILE : HOST_FIND_NONE;
}


//Removes the directory szKernalPath (the kernal's form) and all it holds, its first entry at a time.
static bool KernalRemoveTree(char* szKernalPath)
{
	SHeapSystemCall		sCall;
	SHostFileCall		sFileCall;
	SHostDirectoryEntry	sEntry;
	uint32_t			uiLength;
	uint32_t			uiName;
	bool				bRemoved;
	uint16_t			uiResult;

	uiLength = (uint32_t)strlen(szKernalPath);
	for (;;)
	{
		memset(&sCall, 0, sizeof(SHeapSystemCall));
		sCall.uiCall = HOST_SYSTEM_CALL_DIRECTORY;
		sCall.uiPath = (uint32_t)szKernalPath;
		sCall.uiAddress = (uint32_t)&sEntry;
		if (__HeapSystemCall(&sCall) != HOST_KERNAL_SUCCESS)
		{
			break;
		}
		uiName = (uint32_t)strlen(sEntry.szName);
		if (uiLength + 1 + uiName + 1 > HOST_PATH_LENGTH)
		{
			return false;
		}
		szKernalPath[uiLength] = '\\';
		memcpy(&szKernalPath[uiLength + 1], sEntry.szName, uiName + 1);
		if (sEntry.uiAttributes & HOST_KERNAL_ATTRIBUTE_DIRECTORY)
		{
			bRemoved = KernalRemoveTree(szKernalPath);
		}
		else
		{
			memset(&sCall, 0, sizeof(SHeapSystemCall));
			sCall.uiCall = HOST_SYSTEM_CALL_FILE_DELETE;
			sCall.uiPath = (uint32_t)szKernalPath;
			bRemoved = (__HeapSystemCall(&sCall) == HOST_KERNAL_SUCCESS);
		}
		szKernalPath[uiLength] = '\0';
		if (!bRemoved)
		{
			return false;
		}
	}
	memset(&sFileCall, 0, sizeof(SHostFileCall));
	sFileCall.uiPath = (uint32_t)szKernalPath;
	uiResult = KernalFileCall(&sFileCall, HOST_FILE_CALL_REMOVE_DIRECTORY, 0);
	return (uiResult == HOST_KERNAL_SUCCESS) || (uiResult == HOST_KERNAL_NOT_FOUND);		//Not there is already removed.
}


//Removes szPath and all it holds, unless it is the program's own folder or one it is in (as the host device won't).
static int KernalRemoveDirectory(const char* szPath)
{
	uint32_t	uiLength;

	LIBC65_LOCK(gsHostLock);
	if (!KernalPath(szPath, gszHostOther) || !KernalPath(KernalDirectory(), gszHostPath))
	{
		return 0;
	}
	uiLength = (uint32_t)strlen(gszHostOther);
	if ((strcmp(gszHostOther, "\\") == 0) || ((strncmp(gszHostPath, gszHostOther, uiLength) == 0) && ((gszHostPath[uiLength] == '\0') || (gszHostPath[uiLength] == '\\'))))
	{
		return 0;
	}
	return KernalRemoveTree(gszHostOther) ? 1 : 0;
}
#endif // __W65C816__


static uint32_t Command(int iCommand)
{
	HOST_COMMAND = (unsigned char)iCommand;
	return HOST_RESULT;
}


static long long CommandLong(int iCommand)
{
	uint32_t	uiLow;
	uint32_t	uiHigh;

	HOST_COMMAND = (unsigned char)iCommand;
	uiLow = HOST_RESULT;
	uiHigh = HOST_RESULT_HIGH;
	return (long long)(((unsigned long long)uiHigh << 32) | uiLow);
}


static uint32_t PathCommand(int iCommand, const char* szPath)
{
	HOST_ARGUMENT_0 = (uint32_t)szPath;
	return Command(iCommand);
}


static uint32_t TransferCommand(int iCommand, int iHandle, uint32_t uiBuffer, uint32_t uiBytes)
{
	HOST_ARGUMENT_0 = (uint32_t)iHandle;
	HOST_ARGUMENT_1 = uiBuffer;
	HOST_ARGUMENT_2 = uiBytes;
	return Command(iCommand);
}


int HostOpen(const char* szPath, int iMode) noexcept
{
#if defined(__W65C816__)
	SHostFileCall	sCall;

	if (IsKernal())
	{
		LIBC65_LOCK(gsHostLock);
		memset(&sCall, 0, sizeof(SHostFileCall));
		if (!KernalPath(szPath, gszHostPath))
		{
			return 0;
		}
		sCall.uiPath = (uint32_t)gszHostPath;
		sCall.uiLength = (uint32_t)iMode;
		return (KernalFileCall(&sCall, HOST_FILE_CALL_OPEN, 0) == HOST_KERNAL_SUCCESS) ? (int)sCall.uiHandle : 0;
	}
#endif
	HOST_ARGUMENT_0 = (uint32_t)szPath;
	HOST_ARGUMENT_1 = (uint32_t)iMode;
	return (int)Command(HOST_OPEN);
}


int HostClose(int iHandle) noexcept
{
#if defined(__W65C816__)
	if (IsKernal())
	{
		return KernalHandleDone(HOST_FILE_CALL_CLOSE, iHandle);
	}
#endif
	HOST_ARGUMENT_0 = (uint32_t)iHandle;
	return (int)Command(HOST_CLOSE);
}


uint32_t HostRead(int iHandle, void* pvBuffer, uint32_t uiBytes) noexcept
{
#if defined(__W65C816__)
	if (IsKernal())
	{
		return KernalHandleTransfer(HOST_FILE_CALL_READ, iHandle, (uint32_t)pvBuffer, uiBytes);
	}
#endif
	return TransferCommand(HOST_READ_FILE, iHandle, (uint32_t)pvBuffer, uiBytes);
}


//noinspection DuplicatedCode: HostRead's steps with a call and a command of its own.
uint32_t HostWrite(int iHandle, const void* pvBuffer, uint32_t uiBytes) noexcept
{
#if defined(__W65C816__)
	if (IsKernal())
	{
		return KernalHandleTransfer(HOST_FILE_CALL_WRITE, iHandle, (uint32_t)pvBuffer, uiBytes);
	}
#endif
	return TransferCommand(HOST_WRITE_FILE, iHandle, (uint32_t)pvBuffer, uiBytes);
}


int HostSeek(int iHandle, long long iOffset, int iOrigin) noexcept
{
#if defined(__W65C816__)
	bool		bDone;
	uint32_t	uiBase;

	if (IsKernal())
	{
		//The kernal's positions are 32 bits, as a FAT file's are, and its offset from where the file is or from its end
		//is a signed 32 bits.  A position past 4GB or before the start is refused here, where the kernal would be given
		//only the offset's low half; an offset from where the file is or from its end that is too long for the call is
		//made one from the start.
		if ((iOffset > 0xFFFFFFFFLL) || (iOffset < -0xFFFFFFFFLL))
		{
			return 0;
		}
		if (((iOrigin == HOST_SEEK_CUR) || (iOrigin == HOST_SEEK_END)) && ((iOffset > 0x7FFFFFFFLL) || (iOffset < -0x80000000LL)))
		{
			uiBase = KernalHandleCall((iOrigin == HOST_SEEK_CUR) ? HOST_FILE_CALL_TELL : HOST_FILE_CALL_SIZE, iHandle, 0, 0, 0, &bDone);
			if (!bDone)
			{
				return 0;
			}
			iOffset += (long long)uiBase;
			iOrigin = HOST_SEEK_SET;
		}
		if ((iOrigin == HOST_SEEK_SET) && ((iOffset < 0) || (iOffset > 0xFFFFFFFFLL)))
		{
			return 0;
		}
		KernalHandleCall(HOST_FILE_CALL_SEEK, iHandle, 0, (uint32_t)iOrigin, (uint32_t)iOffset, &bDone);
		return bDone ? 1 : 0;
	}
#endif
	HOST_ARGUMENT_0 = (uint32_t)iHandle;
	HOST_ARGUMENT_1 = (uint32_t)iOffset;
	HOST_ARGUMENT_2 = (uint32_t)((unsigned long long)iOffset >> 32);
	HOST_ARGUMENT_3 = (uint32_t)iOrigin;
	return (int)Command(HOST_SEEK);
}


long long HostTell(int iHandle) noexcept
{
#if defined(__W65C816__)
	if (IsKernal())
	{
		return KernalHandlePosition(HOST_FILE_CALL_TELL, iHandle);
	}
#endif
	HOST_ARGUMENT_0 = (uint32_t)iHandle;
	return CommandLong(HOST_TELL);
}


//noinspection DuplicatedCode: HostTell's steps with a call and a command of its own.
long long HostSize(int iHandle) noexcept
{
#if defined(__W65C816__)
	if (IsKernal())
	{
		return KernalHandlePosition(HOST_FILE_CALL_SIZE, iHandle);
	}
#endif
	HOST_ARGUMENT_0 = (uint32_t)iHandle;
	return CommandLong(HOST_SIZE);
}


int HostTruncate(int iHandle, long long iSize) noexcept
{
#if defined(__W65C816__)
	bool	bDone;

	if (IsKernal())
	{
		if ((iSize < 0) || (iSize > 0xFFFFFFFFLL))
		{
			return 0;	//The kernal's sizes are 32 bits, as a FAT file's are.
		}
		KernalHandleCall(HOST_FILE_CALL_TRUNCATE, iHandle, 0, 0, (uint32_t)iSize, &bDone);
		return bDone ? 1 : 0;
	}
#endif
	HOST_ARGUMENT_0 = (uint32_t)iHandle;
	HOST_ARGUMENT_1 = (uint32_t)iSize;
	HOST_ARGUMENT_2 = (uint32_t)((unsigned long long)iSize >> 32);
	return (int)Command(HOST_TRUNCATE_FILE);
}


//noinspection DuplicatedCode: HostClose's steps with a call and a command of its own.
int HostFlush(int iHandle) noexcept
{
#if defined(__W65C816__)
	if (IsKernal())
	{
		return KernalHandleDone(HOST_FILE_CALL_FLUSH, iHandle);
	}
#endif
	HOST_ARGUMENT_0 = (uint32_t)iHandle;
	return (int)Command(HOST_FLUSH);
}


int HostDelete(const char* szPath) noexcept
{
#if defined(__W65C816__)
	uint16_t	uiResult;

	if (IsKernal())
	{
		//A file that isn't there is already deleted, as the simulators' host (CFileUtil::Delete) has it.
		uiResult = KernalSystemCall(HOST_SYSTEM_CALL_FILE_DELETE, szPath, 0, NULL);
		return ((uiResult == HOST_KERNAL_SUCCESS) || (uiResult == HOST_KERNAL_NOT_FOUND)) ? 1 : 0;
	}
#endif
	return (int)PathCommand(HOST_DELETE, szPath);
}


int HostRename(const char* szOld, const char* szNew) noexcept
{
#if defined(__W65C816__)
	SHostFileCall	sCall;

	if (IsKernal())
	{
		LIBC65_LOCK(gsHostLock);
		if (!KernalPath(szNew, gszHostOther))
		{
			return 0;
		}
		memset(&sCall, 0, sizeof(SHostFileCall));
		if (!KernalPath(szOld, gszHostPath))
		{
			return 0;
		}
		sCall.uiPath = (uint32_t)gszHostPath;
		sCall.uiAddress = (uint32_t)gszHostOther;
		return (KernalFileCall(&sCall, HOST_FILE_CALL_RENAME, 0) == HOST_KERNAL_SUCCESS) ? 1 : 0;
	}
#endif
	HOST_ARGUMENT_0 = (uint32_t)szOld;
	HOST_ARGUMENT_1 = (uint32_t)szNew;
	return (int)Command(HOST_RENAME);
}


int HostExists(const char* szPath) noexcept
{
#if defined(__W65C816__)
	uint32_t	uiSize;

	if (IsKernal())
	{
		return (KernalFind(szPath, &uiSize) != HOST_FIND_NONE) ? 1 : 0;
	}
#endif
	return (int)PathCommand(HOST_EXISTS, szPath);
}


long long HostFileSize(const char* szPath) noexcept
{
#if defined(__W65C816__)
	uint32_t	uiSize;

	if (IsKernal())
	{
		return (KernalFind(szPath, &uiSize) == HOST_FIND_FILE) ? (long long)uiSize : -1;
	}
#endif
	HOST_ARGUMENT_0 = (uint32_t)szPath;
	return CommandLong(HOST_FILE_SIZE);
}


int HostMakeDir(const char* szPath) noexcept
{
#if defined(__W65C816__)
	if (IsKernal())
	{
		return (KernalSystemCall(HOST_SYSTEM_CALL_MAKE_DIRECTORY, szPath, 0, NULL) == HOST_KERNAL_SUCCESS) ? 1 : 0;
	}
#endif
	return (int)PathCommand(HOST_MAKE_DIR, szPath);
}


int HostRemoveDir(const char* szPath) noexcept
{
#if defined(__W65C816__)
	if (IsKernal())
	{
		return KernalRemoveDirectory(szPath);
	}
#endif
	return (int)PathCommand(HOST_REMOVE_DIR, szPath);
}


int HostIsDirectory(const char* szPath) noexcept
{
#if defined(__W65C816__)
	uint32_t	uiSize;

	if (IsKernal())
	{
		return (KernalFind(szPath, &uiSize) == HOST_FIND_DIRECTORY) ? 1 : 0;
	}
#endif
	return (int)PathCommand(HOST_IS_DIRECTORY, szPath);
}


int HostTouch(const char* szPath) noexcept
{
#if defined(__W65C816__)
	SHostFileCall	sCall;

	if (IsKernal())
	{
		return (KernalPathCall(HOST_FILE_CALL_TOUCH, szPath, &sCall) == HOST_KERNAL_SUCCESS) ? 1 : 0;
	}
#endif
	return (int)PathCommand(HOST_TOUCH, szPath);
}


int HostCurrentDirectory(char* szDest, uint32_t uiSize) noexcept
{
#if defined(__W65C816__)
	const char*	szDirectory;
	uint32_t	uiLength;

	if (IsKernal())
	{
		szDirectory = KernalDirectory();
		uiLength = (uint32_t)strlen(szDirectory);
		if (uiLength + 1 > uiSize)
		{
			return 0;
		}
		memcpy(szDest, szDirectory, uiLength + 1);
		return (int)uiLength;
	}
#endif
	HOST_ARGUMENT_0 = (uint32_t)szDest;
	HOST_ARGUMENT_1 = uiSize;
	return (int)Command(HOST_CURRENT_DIR);
}


int HostFindFile(const char* szDirectory, uint32_t uiIndex, char* szName, uint32_t uiSize) noexcept
{
#if defined(__W65C816__)
	SHostDirectoryEntry	sEntry;
	uint32_t			uiLength;

	if (IsKernal())
	{
		if (KernalSystemCall(HOST_SYSTEM_CALL_DIRECTORY, szDirectory, (uint16_t)uiIndex, &sEntry) != HOST_KERNAL_SUCCESS)
		{
			return HOST_FIND_NONE;
		}
		uiLength = (uint32_t)strlen(sEntry.szName);
		if (uiLength + 1 <= uiSize)
		{
			memcpy(szName, sEntry.szName, uiLength + 1);
		}
		return (sEntry.uiAttributes & HOST_KERNAL_ATTRIBUTE_DIRECTORY) ? HOST_FIND_DIRECTORY : HOST_FIND_FILE;
	}
#endif
	HOST_ARGUMENT_0 = (uint32_t)szDirectory;
	HOST_ARGUMENT_1 = uiIndex;
	HOST_ARGUMENT_2 = (uint32_t)szName;
	HOST_ARGUMENT_3 = uiSize;
	return (int)Command(HOST_FIND_FILE_CMD);
}


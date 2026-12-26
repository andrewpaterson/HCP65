//Formatted output and files for the 65C64, in C++ for the 65C64 generator.  stdout and stderr write to the
//console at 00FF:0100 (each byte stored there is printed); stdin reads the console's input at 00FF:0104.  Under the
//HCP65 kernal (W65C816) they are the kernal's console instead: its standard handles.  Files are the host's (host.h).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <host.h>
#include <libc65lock.h>


//The console: a byte stored here is printed.
#define CONSOLE_ADDRESS		0x00FF0100

//The console's input (CAsm65Memory's ASM65_CONSOLE_INPUT): storing to CONSOLE_INPUT takes the next byte (the host
//may wait for it), then CONSOLE_STATUS is 1 with the byte in CONSOLE_DATA, or 0 when the input has ended.
#define CONSOLE_INPUT		0x00FF0104
#define CONSOLE_STATUS		0x00FF0105
#define CONSOLE_DATA		0x00FF0106


struct FILE
{
	int			iKind;		//FILE_CONSOLE, FILE_HOST or FILE_CLOSED.
	int			iHandle;	//The host's handle.
	int			iError;
	//noinspection LockConsistency: feof reads one int, which can be old as soon as it is returned either way.
	int			iEnd;
#if defined(__W65C816__)
	FILE*		pcNext;		//The open host files, gpcFiles's list.
	char*		pcBuffer;	//Under the kernal, what was written and isn't in the file yet (NULL before the first write,
							//unless setvbuf gave one).
	uint16_t	uiBuffered;
	uint16_t	uiBufferSize;	//0 unbuffered (setvbuf's _IONBF).
	uint8_t		uiBufferMode;	//_IOFBF or _IOLBF (written at each newline too); _IONBF.
	bool		bOwnBuffer;		//pcBuffer is Libc65's, freed when the file closes; else setvbuf's caller's.
#endif // __W65C816__
};


#define FILE_CLOSED		0
#define FILE_CONSOLE	1
#define FILE_HOST		2


static FILE		gsStdin = { FILE_CONSOLE, 0, 0, 0 };
static FILE		gsStdout = { FILE_CONSOLE, 0, 0, 0 };
static FILE		gsStderr = { FILE_CONSOLE, 0, 0, 0 };

FILE*	stdin = &gsStdin;
FILE*	stdout = &gsStdout;
FILE*	stderr = &gsStderr;

//stdio's locks in a program with threads (libc65lock.h).  Reading the console (stdin) has one of its own, as a read
//waits for what is typed and the other threads go on writing meanwhile; everything else (the files, their list, the
//console's line) has gsStdioLock, which a read of the console takes too, briefly, to write the line first.  A function
//holds its file's lock throughout, so that what one printf or fputs writes isn't mixed with another thread's.
LIBC65_LOCK_DECLARE(gsStdioLock)
LIBC65_LOCK_DECLARE(gsStdioInputLock)
#if LIBC65_LOCKS
static SLibc65Lock* StdioLockOf(FILE* pcFile)
{
	return (pcFile == &gsStdin) ? &gsStdioInputLock : &gsStdioLock;
}
#endif // LIBC65_LOCKS


//Where formatted output goes: a file, or a buffer of uiSize bytes (the count goes on past it).
struct SFormatOutput
{
	//noinspection LockConsistency: each printf's is a local of its own.
	FILE*	pcFile;
	//noinspection LockConsistency: as pcFile.
	char*	szDest;
	//noinspection LockConsistency: as pcFile.
	size_t	uiSize;
	//noinspection LockConsistency: as pcFile.
	size_t	uiCount;
};


#if defined(__W65C816__)
//Under the HCP65 kernal (its heap block at 00FF:0300 has the HEAP marker, as stdlib.cpp reads it) the console is the
//kernal's: stdout and stderr are written to its standard output a line at a time, one device call (COP 12) a line
//rather than a byte, and stdin is read from its standard input.  The line is written when it ends, when it is full, at
//fflush of stdout or stderr, and when the program ends (UserStart.asm's __StdioFlush, and exit).
#define STDIO_KERNAL_MARKER			(*(volatile uint32_t*)0x00FF0304)
#define STDIO_KERNAL_HEAP_MARKER	0x50414548
#define STDIO_KERNAL_LINE_SIZE		128

//HCP65User.h's SKernalDeviceCall, KERNAL_DEVICE_CALL_*, KERNAL_STANDARD_* and KERNAL_CONSOLE_WAIT_INPUT (Libc65
//doesn't use HCP65/User).
#define STDIO_DEVICE_CALL_READ		3
#define STDIO_DEVICE_CALL_WRITE		4
#define STDIO_DEVICE_CALL_WAIT		6
#define STDIO_STANDARD_INPUT		0
#define STDIO_STANDARD_OUTPUT		1
#define STDIO_WAIT_INPUT			0
#define STDIO_WAIT_TICKS			0xFFFF

struct SStdioDeviceCall
{
	uint16_t	uiCall;
	uint16_t	uiHandle;
	uint16_t	uiUnit;
	uint16_t	uiCode;
	uint32_t	uiValue;
	uint32_t	uiAddress;
	uint32_t	uiLength;
	uint32_t	uiResult;
};

//stdlibW65C816.asm: COP 12, the kernal's device call.
extern "C" uint16_t	__StdioDeviceCall(SStdioDeviceCall* psCall) noexcept;

static char		gacKernalLine[STDIO_KERNAL_LINE_SIZE];
static uint16_t	guiKernalLine;


static bool IsKernalConsole(void)
{
	return STDIO_KERNAL_MARKER == STDIO_KERNAL_HEAP_MARKER;
}


static uint32_t KernalConsoleCall(uint16_t uiCall, uint16_t uiHandle, void* pv, uint32_t uiLength, uint16_t uiCode)
{
	SStdioDeviceCall	sCall;

	memset(&sCall, 0, sizeof(SStdioDeviceCall));
	sCall.uiCall = uiCall;
	sCall.uiHandle = uiHandle;
	sCall.uiCode = uiCode;
	sCall.uiAddress = (uint32_t)pv;
	sCall.uiLength = uiLength;
	if (__StdioDeviceCall(&sCall) != 0)
	{
		return 0;
	}
	return sCall.uiResult;
}
#endif // __W65C816__


#if defined(__W65C816__)
//Under the kernal a file is written STDIO_FILE_BUFFER_SIZE bytes at a time, not a call (COP 16) for each fwrite: a
//byte written with fputc was a call of its own.  setvbuf sets another size, or none.  What is buffered is written before
//the file is read, sought, told, flushed or closed, and when the program ends (__StdioFlush).  The
//65 suites' host is called for each, as before.
#define STDIO_FILE_BUFFER_SIZE		512

static FILE*	gpcFiles;


static bool FileFlushBuffer(FILE* pcFile)
{
	uint16_t	uiBuffered;

	uiBuffered = pcFile->uiBuffered;
	if (uiBuffered == 0)
	{
		return true;
	}
	pcFile->uiBuffered = 0;
	if (HostWrite(pcFile->iHandle, pcFile->pcBuffer, uiBuffered) != uiBuffered)
	{
		pcFile->iError = 1;
		return false;
	}
	return true;
}
#endif // __W65C816__


//The line written so far, to the kernal's console (nothing elsewhere).
static void KernalLineFlush(void)
{
#if defined(__W65C816__)
	LIBC65_LOCK(gsStdioLock);
	if (guiKernalLine > 0)
	{
		KernalConsoleCall(STDIO_DEVICE_CALL_WRITE, STDIO_STANDARD_OUTPUT, gacKernalLine, guiKernalLine, 0);
		guiKernalLine = 0;
	}
#endif // __W65C816__
}


//What is waiting to be written when the program ends: the kernal console's line and the files' buffers.
extern "C" void __StdioFlush(void) noexcept
{
#if defined(__W65C816__)
	FILE*	pcFile;

	LIBC65_LOCK(gsStdioLock);
	KernalLineFlush();
	for (pcFile = gpcFiles; pcFile; pcFile = pcFile->pcNext)
	{
		FileFlushBuffer(pcFile);
	}
#endif // __W65C816__
}


static void ConsoleWrite(char c)
{
#if defined(__W65C816__)
	if (IsKernalConsole())
	{
		gacKernalLine[guiKernalLine++] = c;
		if ((c == '\n') || (guiKernalLine == STDIO_KERNAL_LINE_SIZE))
		{
			KernalLineFlush();
		}
		return;
	}
#endif // __W65C816__
	*(volatile char*)CONSOLE_ADDRESS = c;
}


//Up to uiBytes of the console's input, fewer if it ends.  The kernal's waits for what is typed.
static uint32_t ConsoleRead(char* pc, uint32_t uiBytes)
{
	uint32_t	i;

#if defined(__W65C816__)
	if (IsKernalConsole())
	{
		KernalLineFlush();
		do
		{
			i = KernalConsoleCall(STDIO_DEVICE_CALL_READ, STDIO_STANDARD_INPUT, pc, uiBytes, 0);
			if (i == 0)
			{
				KernalConsoleCall(STDIO_DEVICE_CALL_WAIT, STDIO_STANDARD_INPUT, NULL, 0, STDIO_WAIT_TICKS);
			}
		}
		while (i == 0);
		return i;
	}
#endif // __W65C816__
	for (i = 0; i < uiBytes; i++)
	{
		*(volatile unsigned char*)CONSOLE_INPUT = 0;
		if (*(volatile unsigned char*)CONSOLE_STATUS == 0)
		{
			break;
		}
		pc[i] = *(volatile char*)CONSOLE_DATA;
	}
	return i;
}


int fputc(int c, FILE* pcFile) noexcept
{
	char	cByte;

	cByte = (char)c;
	if (fwrite(&cByte, 1, 1, pcFile) != 1)
	{
		return EOF;
	}
	return (unsigned char)c;
}


int putchar(int c) noexcept
{
	return fputc(c, stdout);
}


int fputs(const char* sz, FILE* pcFile) noexcept
{
	LIBC65_LOCK(*StdioLockOf(pcFile));
	while (*sz)
	{
		if (fputc(*sz, pcFile) == EOF)
		{
			return EOF;
		}
		sz++;
	}
	return 0;
}


int puts(const char* sz) noexcept
{
	LIBC65_LOCK(gsStdioLock);
	if (fputs(sz, stdout) == EOF)
	{
		return EOF;
	}
	return putchar('\n');
}


//"r", "w", "a" then "+" for reading and writing; "b" and "t" make no difference.
FILE* fopen(const char* szName, const char* szMode) noexcept
{
	FILE*	pcFile;
	int		iMode;
	int		iHandle;

	if (szMode[0] == 'r')
	{
		iMode = HOST_READ;
	}
	else if (szMode[0] == 'w')
	{
		iMode = HOST_WRITE | HOST_CREATE | HOST_TRUNCATE;
	}
	else if (szMode[0] == 'a')
	{
		iMode = HOST_WRITE | HOST_CREATE | HOST_APPEND;
	}
	else
	{
		return NULL;
	}
	if (strchr(szMode, '+'))
	{
		iMode |= HOST_READ | HOST_WRITE;
	}

	LIBC65_LOCK(gsStdioLock);
	iHandle = HostOpen(szName, iMode);
	if (iHandle == 0)
	{
		return NULL;
	}
	//noinspection MallocObject: the C library has no NewMalloc, and every field is set below.
	pcFile = (FILE*)malloc(sizeof(FILE));
	pcFile->iKind = FILE_HOST;
	pcFile->iHandle = iHandle;
	pcFile->iError = 0;
	pcFile->iEnd = 0;
#if defined(__W65C816__)
	pcFile->pcBuffer = NULL;
	pcFile->uiBuffered = 0;
	pcFile->uiBufferSize = STDIO_FILE_BUFFER_SIZE;
	pcFile->uiBufferMode = _IOFBF;
	pcFile->bOwnBuffer = true;
	pcFile->pcNext = gpcFiles;
	gpcFiles = pcFile;
#endif // __W65C816__
	return pcFile;
}


int fclose(FILE* pcFile) noexcept
{
	int		iResult;

	if (!pcFile || (pcFile->iKind != FILE_HOST))
	{
		return EOF;
	}
	LIBC65_LOCK(gsStdioLock);
	iResult = 0;
#if defined(__W65C816__)
	FILE**	ppcFile;

	if (!FileFlushBuffer(pcFile))
	{
		iResult = EOF;
	}
	if (pcFile->bOwnBuffer)
	{
		free(pcFile->pcBuffer);
	}
	for (ppcFile = &gpcFiles; *ppcFile; ppcFile = &(*ppcFile)->pcNext)
	{
		if (*ppcFile == pcFile)
		{
			*ppcFile = pcFile->pcNext;
			break;
		}
	}
#endif // __W65C816__
	if (!HostClose(pcFile->iHandle))
	{
		iResult = EOF;
	}
	pcFile->iKind = FILE_CLOSED;
	free(pcFile);
	return iResult;
}


//fread's work, with sizes and counts of 32 bits: size times count can be more than a size_t holds on the W65C816
//(16 bits), and fread32 is given more than one of either.  Nothing is read if the bytes don't fit 32 bits.
static uint32_t FileRead(void* pv, uint32_t uiSize, uint32_t uiCount, FILE* pcFile)
{
	uint32_t	uiBytes;
	uint32_t	uiRead;

	if (!pcFile || (pcFile->iKind == FILE_CLOSED) || (uiSize == 0) || (uiCount == 0) || (uiCount > 0xFFFFFFFF / uiSize))
	{
		return 0;
	}
	LIBC65_LOCK(*StdioLockOf(pcFile));
	uiBytes = uiSize * uiCount;
	if (pcFile->iKind == FILE_CONSOLE)
	{
		uiRead = ConsoleRead((char*)pv, uiBytes);
	}
	else
	{
#if defined(__W65C816__)
		if (!FileFlushBuffer(pcFile))
		{
			return 0;
		}
#endif // __W65C816__
		uiRead = HostRead(pcFile->iHandle, pv, uiBytes);
	}
	if (uiRead < uiBytes)
	{
		pcFile->iEnd = 1;
	}
	return uiRead / uiSize;
}


#if defined(__W65C816__)
//uiBytes of pc into pcFile's buffer, the buffer written when it is full (and, line buffered, when a newline went in);
//as many as it is, written straight to the file.  Unbuffered, written straight.  How many were taken.
static uint32_t FileWriteBuffered(FILE* pcFile, const char* pc, uint32_t uiBytes)
{
	uint32_t	uiSize;

	uiSize = pcFile->uiBufferSize;
	if (uiSize == 0)
	{
		return (uint32_t)HostWrite(pcFile->iHandle, pc, uiBytes);
	}
	if (!pcFile->pcBuffer)
	{
		pcFile->pcBuffer = (char*)malloc((size_t)uiSize);
		if (!pcFile->pcBuffer)
		{
			return (uint32_t)HostWrite(pcFile->iHandle, pc, uiBytes);
		}
	}
	if (pcFile->uiBuffered + uiBytes > uiSize)
	{
		if (!FileFlushBuffer(pcFile))
		{
			return 0;
		}
		if (uiBytes >= uiSize)
		{
			return (uint32_t)HostWrite(pcFile->iHandle, pc, uiBytes);
		}
	}
	memcpy(&pcFile->pcBuffer[pcFile->uiBuffered], pc, (size_t)uiBytes);
	pcFile->uiBuffered = (uint16_t)(pcFile->uiBuffered + uiBytes);
	if ((pcFile->uiBufferMode == _IOLBF) && memchr(pc, '\n', (size_t)uiBytes))
	{
		if (!FileFlushBuffer(pcFile))
		{
			return 0;
		}
	}
	return uiBytes;
}
#endif // __W65C816__


//A file's buffer under the kernal, before anything is written to it: _IOFBF written when it is full, _IOLBF also
//after a newline, _IONBF none (each write a kernal call).  pcBuffer of uiSize bytes is used, and stays the caller's;
//NULL and Libc65 makes one of uiSize (0: 512, BUFSIZ) at the first write.  Elsewhere a file isn't buffered, and the
//mode is only checked.  Refused (non zero) for the console, an unknown mode, or once written to.
int setvbuf(FILE* pcFile, char* pcBuffer, int iMode, size_t uiSize) noexcept
{
	if (!pcFile || (pcFile->iKind != FILE_HOST) || ((iMode != _IOFBF) && (iMode != _IOLBF) && (iMode != _IONBF)))
	{
		return -1;
	}
	LIBC65_LOCK(gsStdioLock);
#if defined(__W65C816__)
	if ((pcFile->uiBuffered > 0) || (pcFile->bOwnBuffer && pcFile->pcBuffer))
	{
		return -1;
	}
	pcFile->uiBufferMode = (uint8_t)iMode;
	if (iMode == _IONBF)
	{
		pcFile->uiBufferSize = 0;
		pcFile->pcBuffer = NULL;
		pcFile->bOwnBuffer = true;
		return 0;
	}
	if (uiSize == 0)
	{
		if (pcBuffer)
		{
			return -1;
		}
		uiSize = STDIO_FILE_BUFFER_SIZE;
	}
	pcFile->uiBufferSize = (uint16_t)uiSize;
	pcFile->pcBuffer = pcBuffer;
	pcFile->bOwnBuffer = (pcBuffer == NULL);
#else
	(void)pcBuffer;
	(void)uiSize;
#endif // __W65C816__
	return 0;
}


//setvbuf full buffered in pcBuffer (BUFSIZ bytes), or unbuffered if it is NULL.
void setbuf(FILE* pcFile, char* pcBuffer) noexcept
{
	setvbuf(pcFile, pcBuffer, pcBuffer ? _IOFBF : _IONBF, BUFSIZ);
}


//fwrite's work, as FileRead is fread's.
static uint32_t FileWrite(const void* pv, uint32_t uiSize, uint32_t uiCount, FILE* pcFile)
{
	const char*	pc;
	uint32_t	uiBytes;
	uint32_t	i;

	if (!pcFile || (uiSize == 0) || (uiCount == 0) || (uiCount > 0xFFFFFFFF / uiSize))
	{
		return 0;
	}
	LIBC65_LOCK(gsStdioLock);
	uiBytes = uiSize * uiCount;
	if (pcFile->iKind == FILE_CONSOLE)
	{
		pc = (const char*)pv;
		for (i = 0; i < uiBytes; i++)
		{
			ConsoleWrite(pc[i]);
		}
		return uiCount;
	}
	if (pcFile->iKind == FILE_HOST)
	{
#if defined(__W65C816__)
		if (IsKernalConsole())
		{
			return FileWriteBuffered(pcFile, (const char*)pv, uiBytes) / uiSize;
		}
#endif // __W65C816__
		return HostWrite(pcFile->iHandle, pv, uiBytes) / uiSize;
	}
	return 0;
}


size_t fread(void* pv, size_t uiSize, size_t uiCount, FILE* pcFile) noexcept
{
	return (size_t)FileRead(pv, uiSize, uiCount, pcFile);
}


size_t fwrite(const void* pv, size_t uiSize, size_t uiCount, FILE* pcFile) noexcept
{
	return (size_t)FileWrite(pv, uiSize, uiCount, pcFile);
}


#if defined(__W65C816__)
unsigned long fread32(void* pv, unsigned long uiSize, unsigned long uiCount, FILE* pcFile) noexcept
{
	return FileRead(pv, uiSize, uiCount, pcFile);
}


unsigned long fwrite32(const void* pv, unsigned long uiSize, unsigned long uiCount, FILE* pcFile) noexcept
{
	return FileWrite(pv, uiSize, uiCount, pcFile);
}
#endif // __W65C816__


int fseek(FILE* pcFile, long iOffset, int iOrigin) noexcept
{
	if (!pcFile || (pcFile->iKind != FILE_HOST))
	{
		return -1;
	}
	LIBC65_LOCK(gsStdioLock);
	pcFile->iEnd = 0;
#if defined(__W65C816__)
	if (!FileFlushBuffer(pcFile))
	{
		return -1;
	}
#endif // __W65C816__
	return HostSeek(pcFile->iHandle, iOffset, iOrigin) ? 0 : -1;
}


long ftell(FILE* pcFile) noexcept
{
	if (!pcFile || (pcFile->iKind != FILE_HOST))
	{
		return -1;
	}
	LIBC65_LOCK(gsStdioLock);
#if defined(__W65C816__)
	if (!FileFlushBuffer(pcFile))
	{
		return -1;
	}
#endif // __W65C816__
	return (long)HostTell(pcFile->iHandle);
}


int fflush(FILE* pcFile) noexcept
{
	LIBC65_LOCK(gsStdioLock);
	if (pcFile && (pcFile->iKind == FILE_HOST))
	{
#if defined(__W65C816__)
		if (!FileFlushBuffer(pcFile))
		{
			return EOF;
		}
#endif // __W65C816__
		return HostFlush(pcFile->iHandle) ? 0 : EOF;
	}
	if (pcFile == NULL)
	{
		__StdioFlush();
	}
	else if (pcFile->iKind == FILE_CONSOLE)
	{
		KernalLineFlush();
	}
	return 0;
}


int feof(FILE* pcFile) noexcept
{
	return pcFile ? pcFile->iEnd : 1;
}


int fgetc(FILE* pcFile) noexcept
{
	unsigned char	c;

	if (fread(&c, 1, 1, pcFile) != 1)
	{
		return EOF;
	}
	return c;
}


int getchar(void) noexcept
{
	return fgetc(stdin);
}


//Up to iSize - 1 characters, to and with a new line; NULL if the input ended before any.
char* fgets(char* sz, int iSize, FILE* pcFile) noexcept
{
	int		i;
	int		c;

	if (iSize <= 0)
	{
		return NULL;
	}
	LIBC65_LOCK(*StdioLockOf(pcFile));
	for (i = 0; i < iSize - 1; i++)
	{
		c = fgetc(pcFile);
		if (c == EOF)
		{
			break;
		}
		sz[i] = (char)c;
		if (c == '\n')
		{
			i++;
			break;
		}
	}
	if (i == 0)
	{
		return NULL;
	}
	sz[i] = '\0';
	return sz;
}


int remove(const char* szName) noexcept
{
	return HostDelete(szName) ? 0 : -1;
}


int rename(const char* szOld, const char* szNew) noexcept
{
	return HostRename(szOld, szNew) ? 0 : -1;
}


static void Emit(SFormatOutput* psOutput, char c)
{
	if (psOutput->pcFile)
	{
		fputc(c, psOutput->pcFile);
	}
	else if (psOutput->uiCount + 1 < psOutput->uiSize)
	{
		psOutput->szDest[psOutput->uiCount] = c;
	}
	psOutput->uiCount++;
}


static void EmitRepeated(SFormatOutput* psOutput, char c, int iCount)
{
	while (iCount > 0)
	{
		Emit(psOutput, c);
		iCount--;
	}
}


//The flags of a conversion.
#define FORMAT_LEFT		0x01
#define FORMAT_ZERO		0x02
#define FORMAT_PLUS		0x04
#define FORMAT_SPACE	0x08
#define FORMAT_ALTERNATE	0x10
#define FORMAT_UPPER	0x20


//The digits (and prefix and sign) of a conversion padded to its width.
static void EmitField(SFormatOutput* psOutput, const char* szPrefix, const char* szDigits, int iDigits, int iZeros, int iWidth, int iFlags)
{
	int		iPrefix;
	int		iPadding;

	iPrefix = (int)strlen(szPrefix);
	iPadding = iWidth - iPrefix - iZeros - iDigits;
	if ((iPadding > 0) && !(iFlags & FORMAT_LEFT) && !(iFlags & FORMAT_ZERO))
	{
		EmitRepeated(psOutput, ' ', iPadding);
		iPadding = 0;
	}
	while (*szPrefix)
	{
		Emit(psOutput, *szPrefix);
		szPrefix++;
	}
	if ((iPadding > 0) && !(iFlags & FORMAT_LEFT))
	{
		EmitRepeated(psOutput, '0', iPadding);
		iPadding = 0;
	}
	EmitRepeated(psOutput, '0', iZeros);
	while (iDigits > 0)
	{
		Emit(psOutput, *szDigits);
		szDigits++;
		iDigits--;
	}
	EmitRepeated(psOutput, ' ', iPadding);
}


static void FormatInteger(SFormatOutput* psOutput, unsigned long long uiValue, bool bNegative, int iBase, int iWidth, int iPrecision, int iFlags)
{
	char		acDigits[24];
	char		szPrefix[4];
	int			iDigits;
	int			iZeros;
	int			iDigit;
	const char*	szAlphabet;

	szAlphabet = (iFlags & FORMAT_UPPER) ? "0123456789ABCDEF" : "0123456789abcdef";
	iDigits = 0;
	while (uiValue != 0)
	{
		iDigit = (int)(uiValue % (unsigned)iBase);
		uiValue /= (unsigned)iBase;
		acDigits[sizeof(acDigits) - 1 - iDigits] = szAlphabet[iDigit];
		iDigits++;
	}
	if ((iDigits == 0) && (iPrecision != 0))
	{
		acDigits[sizeof(acDigits) - 1] = '0';
		iDigits = 1;
	}

	szPrefix[0] = 0;
	if (bNegative)
	{
		strcpy(szPrefix, "-");
	}
	else if (iFlags & FORMAT_PLUS)
	{
		strcpy(szPrefix, "+");
	}
	else if (iFlags & FORMAT_SPACE)
	{
		strcpy(szPrefix, " ");
	}
	if ((iFlags & FORMAT_ALTERNATE) && (iDigits > 0) && !((iDigits == 1) && (acDigits[sizeof(acDigits) - 1] == '0')))
	{
		if (iBase == 16)
		{
			//noinspection UnboundedFormat: a sign and 0x at most, which szPrefix has room for.
			strcat(szPrefix, (iFlags & FORMAT_UPPER) ? "0X" : "0x");
		}
		else if ((iBase == 8) && (iPrecision <= iDigits))
		{
			strcat(szPrefix, "0");
		}
	}

	iZeros = (iPrecision > iDigits) ? iPrecision - iDigits : 0;
	if (iPrecision >= 0)
	{
		iFlags &= ~FORMAT_ZERO;
	}
	EmitField(psOutput, szPrefix, &acDigits[sizeof(acDigits) - iDigits], iDigits, iZeros, iWidth, iFlags);
}


//The decimal digits of a positive finite double: *piExponent is the power of ten of the first digit.  Each digit
//is worked out from the remainder, so digits past the 17th are not exact.
static void DecimalDigits(double fValue, char* acDigits, int iCount, int* piExponent)
{
	int		iExponent;
	int		i;
	int		iDigit;

	iExponent = 0;
	if (fValue != 0.0)
	{
		while (fValue >= 1e16)
		{
			fValue /= 1e16;
			iExponent += 16;
		}
		while (fValue >= 10.0)
		{
			fValue /= 10.0;
			iExponent++;
		}
		while (fValue < 1e-16)
		{
			fValue *= 1e16;
			iExponent -= 16;
		}
		while (fValue < 1.0)
		{
			fValue *= 10.0;
			iExponent--;
		}
	}
	for (i = 0; i < iCount; i++)
	{
		iDigit = (int)fValue;
		if (iDigit > 9)
		{
			iDigit = 9;
		}
		acDigits[i] = (char)('0' + iDigit);
		fValue = (fValue - iDigit) * 10.0;
	}
	*piExponent = iExponent;
}


//Rounds the first iKeep digits half up.  Returns true if they carried into a new first digit (they are then
//1 followed by zeros).
static bool RoundDigits(char* acDigits, int iKeep, int iCount)
{
	int		i;

	if ((iKeep >= iCount) || (acDigits[iKeep] < '5'))
	{
		return false;
	}
	for (i = iKeep - 1; i >= 0; i--)
	{
		if (acDigits[i] != '9')
		{
			acDigits[i]++;
			return false;
		}
		acDigits[i] = '0';
	}
	if (iKeep > 0)
	{
		acDigits[0] = '1';
	}
	return true;
}


#define FORMAT_FLOAT_DIGITS	40


static void FormatFloat(SFormatOutput* psOutput, double fValue, char cConversion, int iWidth, int iPrecision, int iFlags)
{
	char		acDigits[FORMAT_FLOAT_DIGITS + 2];
	char		acText[FORMAT_FLOAT_DIGITS * 2 + 400];
	char		szPrefix[2];
	int			iExponent;
	int			iLength;
	int			iKeep;
	int			i;
	int			iDigit;
	bool		bNegative;
	bool		bExponent;
	bool		bTrim;
	char		cLower;

	cLower = (char)(cConversion | 0x20);
	if ((cConversion >= 'A') && (cConversion <= 'Z'))
	{
		iFlags |= FORMAT_UPPER;
	}
	if (iPrecision < 0)
	{
		iPrecision = 6;
	}

	bNegative = (fValue < 0.0) || ((fValue == 0.0) && (1.0 / fValue < 0.0));
	if (bNegative)
	{
		fValue = -fValue;
	}
	szPrefix[0] = bNegative ? '-' : (iFlags & FORMAT_PLUS) ? '+' : (iFlags & FORMAT_SPACE) ? ' ' : 0;
	szPrefix[1] = 0;

	if (fValue != fValue)
	{
		EmitField(psOutput, szPrefix, (iFlags & FORMAT_UPPER) ? "NAN" : "nan", 3, 0, iWidth, iFlags & ~FORMAT_ZERO);
		return;
	}
	if (fValue > 1.7976931348623157e308)
	{
		EmitField(psOutput, szPrefix, (iFlags & FORMAT_UPPER) ? "INF" : "inf", 3, 0, iWidth, iFlags & ~FORMAT_ZERO);
		return;
	}

	DecimalDigits(fValue, acDigits, FORMAT_FLOAT_DIGITS, &iExponent);
	if (fValue == 0.0)
	{
		iExponent = 0;
	}

	bTrim = false;
	bExponent = (cLower == 'e');
	if (cLower == 'g')
	{
		//%g: %e if the exponent is below -4 or at least the precision, else %f, without trailing zeros.
		if (iPrecision == 0)
		{
			iPrecision = 1;
		}
		if (RoundDigits(acDigits, iPrecision, FORMAT_FLOAT_DIGITS))
		{
			iExponent++;
		}
		bExponent = (iExponent < -4) || (iExponent >= iPrecision);
		iPrecision = bExponent ? iPrecision - 1 : iPrecision - 1 - iExponent;
		bTrim = !(iFlags & FORMAT_ALTERNATE);
	}

	iLength = 0;
	if (bExponent)
	{
		if ((cLower != 'g') && RoundDigits(acDigits, iPrecision + 1, FORMAT_FLOAT_DIGITS))
		{
			iExponent++;
		}
		acText[iLength++] = acDigits[0];
		if ((iPrecision > 0) || (iFlags & FORMAT_ALTERNATE))
		{
			acText[iLength++] = '.';
		}
		for (i = 1; i <= iPrecision; i++)
		{
			acText[iLength++] = (i < FORMAT_FLOAT_DIGITS) ? acDigits[i] : '0';
		}
	}
	else
	{
		//The digits before the point are the exponent + 1 of them.
		iKeep = iExponent + 1 + iPrecision;
		if (iKeep < 0)
		{
			for (i = 0; i < FORMAT_FLOAT_DIGITS; i++)
			{
				acDigits[i] = '0';
			}
		}
		else if ((cLower != 'g') && RoundDigits(acDigits, iKeep, FORMAT_FLOAT_DIGITS))
		{
			iExponent++;
		}
		else if ((iKeep == 0) && (acDigits[0] >= '5'))
		{
			acDigits[0] = '1';
			iExponent++;
		}
		else if (iKeep == 0)
		{
			acDigits[0] = '0';
		}

		if (iExponent < 0)
		{
			acText[iLength++] = '0';
		}
		for (i = 0; i <= iExponent; i++)
		{
			acText[iLength++] = (i < FORMAT_FLOAT_DIGITS) ? acDigits[i] : '0';
		}
		if ((iPrecision > 0) || (iFlags & FORMAT_ALTERNATE))
		{
			acText[iLength++] = '.';
		}
		for (i = 1; i <= iPrecision; i++)
		{
			iDigit = iExponent + i;
			acText[iLength++] = ((iDigit >= 0) && (iDigit < FORMAT_FLOAT_DIGITS)) ? acDigits[iDigit] : '0';
		}
	}

	if (bTrim)
	{
		for (i = 0; (i < iLength) && (acText[i] != '.'); i++)
		{
		}
		if (i < iLength)
		{
			while (acText[iLength - 1] == '0')
			{
				iLength--;
			}
			if (acText[iLength - 1] == '.')
			{
				iLength--;
			}
		}
	}

	if (bExponent)
	{
		acText[iLength++] = (iFlags & FORMAT_UPPER) ? 'E' : 'e';
		acText[iLength++] = (iExponent < 0) ? '-' : '+';
		if (iExponent < 0)
		{
			iExponent = -iExponent;
		}
		if (iExponent >= 100)
		{
			acText[iLength++] = (char)('0' + iExponent / 100);
		}
		acText[iLength++] = (char)('0' + (iExponent / 10) % 10);
		acText[iLength++] = (char)('0' + iExponent % 10);
	}
	EmitField(psOutput, szPrefix, acText, iLength, 0, iWidth, iFlags);
}


static int Format(SFormatOutput* psOutput, const char* szFormat, va_list vaArguments)
{
	int					iFlags;
	int					iWidth;
	int					iPrecision;
	int					iLength;
	char				c;
	long long			iValue;
	unsigned long long	uiValue;
	const char*			sz;
	int					iBytes;
	char				szChar[2];

	szChar[1] = 0;
	while (*szFormat)
	{
		c = *szFormat++;
		if (c != '%')
		{
			Emit(psOutput, c);
			continue;
		}

		iFlags = 0;
		for (;;)
		{
			c = *szFormat;
			if (c == '-')			iFlags |= FORMAT_LEFT;
			else if (c == '0')		iFlags |= FORMAT_ZERO;
			else if (c == '+')		iFlags |= FORMAT_PLUS;
			else if (c == ' ')		iFlags |= FORMAT_SPACE;
			else if (c == '#')		iFlags |= FORMAT_ALTERNATE;
			else					break;
			szFormat++;
		}

		iWidth = 0;
		if (*szFormat == '*')
		{
			iWidth = va_arg(vaArguments, int);
			if (iWidth < 0)
			{
				iFlags |= FORMAT_LEFT;
				iWidth = -iWidth;
			}
			szFormat++;
		}
		while ((*szFormat >= '0') && (*szFormat <= '9'))
		{
			iWidth = iWidth * 10 + (*szFormat - '0');
			szFormat++;
		}

		iPrecision = -1;
		if (*szFormat == '.')
		{
			szFormat++;
			iPrecision = 0;
			if (*szFormat == '*')
			{
				iPrecision = va_arg(vaArguments, int);
				szFormat++;
			}
			while ((*szFormat >= '0') && (*szFormat <= '9'))
			{
				iPrecision = iPrecision * 10 + (*szFormat - '0');
				szFormat++;
			}
		}

		//The argument's size: int unless l says long, l l (or j) long long, z size_t and t ptrdiff_t (an int is 16
		//bits on the W65C816, and so is size_t; ptrdiff_t is 32).  h and hh narrow it after it is read.
		iLength = 0;
		iBytes = (int)sizeof(int);
		for (;;)
		{
			c = *szFormat;
			if (c == 'h')
			{
				iLength = (iLength == 'h') ? 'H' : 'h';
			}
			else if (c == 'l')
			{
				iBytes = (iLength == 'l') ? (int)sizeof(long long) : (int)sizeof(long);
				iLength = 'l';
			}
			else if ((c == 'j') || (c == 'q'))	iBytes = 8;
			else if (c == 'z')					iBytes = (int)sizeof(size_t);
			else if (c == 't')					iBytes = (int)sizeof(ptrdiff_t);
			else if (c == 'L')					iLength = 'L';
			else if ((c == 'I') && (szFormat[1] == '6') && (szFormat[2] == '4'))
			{
				iBytes = 8;
				szFormat += 2;
			}
			else								break;
			szFormat++;
		}

		c = *szFormat;
		if (c == 0)
		{
			break;
		}
		szFormat++;
		switch (c)
		{
		case 'd':
		case 'i':
			if (iBytes == (int)sizeof(long long))
			{
				iValue = va_arg(vaArguments, long long);
			}
			else if (iBytes == (int)sizeof(int))
			{
				iValue = va_arg(vaArguments, int);
			}
			else
			{
				iValue = va_arg(vaArguments, long);
			}
			if (iLength == 'h')
			{
				iValue = (short)iValue;
			}
			else if (iLength == 'H')
			{
				iValue = (signed char)iValue;
			}
			uiValue = (iValue < 0) ? (unsigned long long)0 - (unsigned long long)iValue : (unsigned long long)iValue;
			FormatInteger(psOutput, uiValue, iValue < 0, 10, iWidth, iPrecision, iFlags);
			break;

		case 'u':
		case 'x':
		case 'X':
		case 'o':
		case 'b':
			if (iBytes == (int)sizeof(long long))
			{
				uiValue = va_arg(vaArguments, unsigned long long);
			}
			else if (iBytes == (int)sizeof(int))
			{
				uiValue = va_arg(vaArguments, unsigned int);
			}
			else
			{
				uiValue = va_arg(vaArguments, unsigned long);
			}
			if (iLength == 'h')
			{
				uiValue = (unsigned short)uiValue;
			}
			else if (iLength == 'H')
			{
				uiValue = (unsigned char)uiValue;
			}
			if (c == 'X')
			{
				iFlags |= FORMAT_UPPER;
			}
			FormatInteger(psOutput, uiValue, false, (c == 'u') ? 10 : (c == 'o') ? 8 : (c == 'b') ? 2 : 16, iWidth, iPrecision, iFlags & ~(FORMAT_PLUS | FORMAT_SPACE));
			break;

		case 'p':
			uiValue = (unsigned long long)(unsigned long)va_arg(vaArguments, void*);  //Pointers and long are 32 bits.
			FormatInteger(psOutput, uiValue, false, 16, iWidth, 8, (iFlags & FORMAT_LEFT) | FORMAT_ALTERNATE);
			break;

		case 'c':
			szChar[0] = (char)va_arg(vaArguments, int);
			EmitField(psOutput, "", szChar, 1, 0, iWidth, iFlags & ~FORMAT_ZERO);
			break;

		case 's':
			sz = va_arg(vaArguments, const char*);
			if (!sz)
			{
				sz = "(null)";
			}
			iBytes = (int)strlen(sz);
			if ((iPrecision >= 0) && (iPrecision < iBytes))
			{
				iBytes = iPrecision;
			}
			EmitField(psOutput, "", sz, iBytes, 0, iWidth, iFlags & ~FORMAT_ZERO);
			break;

		case 'f':
		case 'F':
		case 'e':
		case 'E':
		case 'g':
		case 'G':
			FormatFloat(psOutput, va_arg(vaArguments, double), c, iWidth, iPrecision, iFlags);
			break;

		case 'n':
			*va_arg(vaArguments, int*) = (int)psOutput->uiCount;
			break;

		default:
			//%% and anything unknown is printed as it is.
			Emit(psOutput, c);
			break;
		}
	}

	if (!psOutput->pcFile && (psOutput->uiSize > 0))
	{
		psOutput->szDest[(psOutput->uiCount < psOutput->uiSize) ? psOutput->uiCount : psOutput->uiSize - 1] = 0;
	}
	return (int)psOutput->uiCount;
}


int vsnprintf(char* szDest, size_t uiSize, const char* szFormat, va_list vaArguments) noexcept
{
	SFormatOutput	sOutput;

	sOutput.pcFile = NULL;
	sOutput.szDest = szDest;
	sOutput.uiSize = uiSize;
	sOutput.uiCount = 0;
	return Format(&sOutput, szFormat, vaArguments);
}


int vsprintf(char* szDest, const char* szFormat, va_list vaArguments) noexcept
{
	return vsnprintf(szDest, (size_t)-1, szFormat, vaArguments);
}


int vfprintf(FILE* pcFile, const char* szFormat, va_list vaArguments) noexcept
{
	SFormatOutput	sOutput;

	LIBC65_LOCK(*StdioLockOf(pcFile));
	sOutput.pcFile = pcFile;
	sOutput.szDest = NULL;
	sOutput.uiSize = 0;
	sOutput.uiCount = 0;
	return Format(&sOutput, szFormat, vaArguments);
}


int vprintf(const char* szFormat, va_list vaArguments) noexcept
{
	return vfprintf(stdout, szFormat, vaArguments);
}


int printf(const char* szFormat, ...) noexcept
{
	va_list	vaArguments;
	int		iResult;

	va_start(vaArguments, szFormat);
	iResult = vfprintf(stdout, szFormat, vaArguments);
	va_end(vaArguments);
	return iResult;
}


int fprintf(FILE* pcFile, const char* szFormat, ...) noexcept
{
	va_list	vaArguments;
	int		iResult;

	va_start(vaArguments, szFormat);
	iResult = vfprintf(pcFile, szFormat, vaArguments);
	va_end(vaArguments);
	return iResult;
}


int sprintf(char* szDest, const char* szFormat, ...) noexcept
{
	va_list	vaArguments;
	int		iResult;

	va_start(vaArguments, szFormat);
	iResult = vsnprintf(szDest, (size_t)-1, szFormat, vaArguments);
	va_end(vaArguments);
	return iResult;
}


int snprintf(char* szDest, size_t uiSize, const char* szFormat, ...) noexcept
{
	va_list	vaArguments;
	int		iResult;

	va_start(vaArguments, szFormat);
	iResult = vsnprintf(szDest, uiSize, szFormat, vaArguments);
	va_end(vaArguments);
	return iResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Formatted input from a string: sscanf and vsscanf.  The conversions are
// d, i, u, o, x, X, c, s, [, n, %, and e, f, g and a (strtod's), with *,
// a width and the lengths hh, h, l, ll, j, z, t and L.  There is no p and
// no wide character.  Nothing is kept between calls.
//
//////////////////////////////////////////////////////////////////////////
#define SCAN_LENGTH_CHAR		1
#define SCAN_LENGTH_SHORT		2
#define SCAN_LENGTH_INT			3
#define SCAN_LENGTH_LONG		4
#define SCAN_LENGTH_LONG_LONG	5
#define SCAN_LENGTH_SIZE		6
#define SCAN_LENGTH_PTRDIFF		7

//The longest number text a floating conversion takes: more digits than a double holds change nothing.
#define SCAN_FLOAT_TEXT			64


static bool ScanIsSpace(char c)
{
	return (c == ' ') || ((c >= '\t') && (c <= '\r'));
}


static int ScanDigit(char c)
{
	//noinspection DuplicatedCode: BaseLib's IntelHexDigit, which the C library can't call.
	if ((c >= '0') && (c <= '9'))
	{
		return c - '0';
	}
	if ((c >= 'a') && (c <= 'f'))
	{
		return c - 'a' + 10;
	}
	if ((c >= 'A') && (c <= 'F'))
	{
		return c - 'A' + 10;
	}
	return 99;
}


//Stores an integer conversion's value where the next argument points, as the length says it is.
static void ScanStoreInteger(void* pv, int iLength, unsigned long long uiValue)
{
	if (iLength == SCAN_LENGTH_CHAR)
	{
		*(unsigned char*)pv = (unsigned char)uiValue;
	}
	else if (iLength == SCAN_LENGTH_SHORT)
	{
		*(unsigned short*)pv = (unsigned short)uiValue;
	}
	else if (iLength == SCAN_LENGTH_INT)
	{
		*(unsigned int*)pv = (unsigned int)uiValue;
	}
	else if (iLength == SCAN_LENGTH_LONG)
	{
		*(unsigned long*)pv = (unsigned long)uiValue;
	}
	else if (iLength == SCAN_LENGTH_LONG_LONG)
	{
		*(unsigned long long*)pv = uiValue;
	}
	else if (iLength == SCAN_LENGTH_SIZE)
	{
		*(size_t*)pv = (size_t)uiValue;
	}
	else
	{
		*(ptrdiff_t*)pv = (ptrdiff_t)uiValue;
	}
}


//An integer of at most iWidth characters at sz: a sign, 0x where the base takes it (base 0 is chosen by the prefix),
//digits.  Returns how many characters it is, 0 when there are no digits.  A 0x with no digit after it is taken, x
//and all, as 0, as glibc's is (strtol leaves the x).
static int ScanInteger(const char* sz, int iWidth, int iBase, unsigned long long* puiValue)
{
	unsigned long long	uiValue;
	int					iUsed;
	int					iDigits;
	int					iDigit;
	bool				bNegative;

	iUsed = 0;
	bNegative = false;
	if ((iUsed < iWidth) && ((sz[iUsed] == '-') || (sz[iUsed] == '+')))
	{
		bNegative = sz[iUsed] == '-';
		iUsed++;
	}

	uiValue = 0;
	iDigits = 0;
	if (((iBase == 0) || (iBase == 16)) && (iUsed + 1 < iWidth) && (sz[iUsed] == '0')
		&& ((sz[iUsed + 1] == 'x') || (sz[iUsed + 1] == 'X')))
	{
		iUsed += 2;
		iBase = 16;
		iDigits = 1;  //Its 0.
	}
	else if (iBase == 0)
	{
		iBase = (sz[iUsed] == '0') ? 8 : 10;
	}

	while (iUsed < iWidth)
	{
		iDigit = ScanDigit(sz[iUsed]);
		if (iDigit >= iBase)
		{
			break;
		}
		uiValue = uiValue * (unsigned)iBase + (unsigned)iDigit;
		iUsed++;
		iDigits++;
	}
	if (iDigits == 0)
	{
		return 0;
	}
	*puiValue = bNegative ? (0 - uiValue) : uiValue;
	return iUsed;
}


//A floating point number of at most iWidth characters at sz: a sign, digits with a point, an exponent; or inf,
//infinity or nan.  Returns how many characters it is, 0 when it isn't one.  An exponent's e and sign with no digit
//after them are taken and the number is what came before, as glibc's is (strtod leaves the e).
static int ScanFloat(const char* sz, int iWidth, double* pfValue)
{
	char	szNumber[SCAN_FLOAT_TEXT];
	char*	szEnd;
	int		iUsed;
	int		iDigits;
	int		iNumber;
	char	c;

	if (iWidth > SCAN_FLOAT_TEXT - 1)
	{
		iWidth = SCAN_FLOAT_TEXT - 1;
	}

	iUsed = 0;
	if ((iUsed < iWidth) && ((sz[iUsed] == '-') || (sz[iUsed] == '+')))
	{
		iUsed++;
	}
	c = sz[iUsed] | 0x20;
	if ((c == 'i') || (c == 'n'))
	{
		//strtod takes them whole or not at all.
		iUsed = 0;
		while ((iUsed < iWidth) && (sz[iUsed] != 0))
		{
			szNumber[iUsed] = sz[iUsed];
			iUsed++;
		}
		szNumber[iUsed] = 0;
		*pfValue = strtod(szNumber, &szEnd);
		return (int)(szEnd - szNumber);
	}

	iDigits = 0;
	while ((iUsed < iWidth) && (sz[iUsed] >= '0') && (sz[iUsed] <= '9'))
	{
		iUsed++;
		iDigits++;
	}
	if ((iUsed < iWidth) && (sz[iUsed] == '.'))
	{
		iUsed++;
		while ((iUsed < iWidth) && (sz[iUsed] >= '0') && (sz[iUsed] <= '9'))
		{
			iUsed++;
			iDigits++;
		}
	}
	if (iDigits == 0)
	{
		return 0;
	}
	iNumber = iUsed;
	if ((iUsed < iWidth) && ((sz[iUsed] == 'e') || (sz[iUsed] == 'E')))
	{
		iUsed++;
		if ((iUsed < iWidth) && ((sz[iUsed] == '-') || (sz[iUsed] == '+')))
		{
			iUsed++;
		}
		if ((iUsed < iWidth) && (sz[iUsed] >= '0') && (sz[iUsed] <= '9'))
		{
			while ((iUsed < iWidth) && (sz[iUsed] >= '0') && (sz[iUsed] <= '9'))
			{
				iUsed++;
			}
			iNumber = iUsed;
		}
	}

	memcpy(szNumber, sz, (size_t)iNumber);
	szNumber[iNumber] = 0;
	*pfValue = strtod(szNumber, NULL);
	return iUsed;
}


//The set of a [ conversion, szFormat after the [: a bit for each character it takes.  Returns the format after the
//set's ], or NULL when the set has no end.
static const char* ScanSet(const char* szFormat, unsigned char* auiSet)
{
	bool			bNot;
	unsigned char	uiFirst;
	unsigned char	uiLast;
	unsigned int	ui;

	memset(auiSet, 0, 32);
	bNot = false;
	if (*szFormat == '^')
	{
		bNot = true;
		szFormat++;
	}

	//A ] first is a character of the set.
	do
	{
		uiFirst = (unsigned char)*szFormat;
		if (uiFirst == 0)
		{
			return NULL;
		}
		szFormat++;
		uiLast = uiFirst;
		if ((szFormat[0] == '-') && (szFormat[1] != ']') && (szFormat[1] != 0))
		{
			uiLast = (unsigned char)szFormat[1];
			szFormat += 2;
		}
		for (ui = uiFirst; ui <= uiLast; ui++)
		{
			auiSet[ui >> 3] |= (unsigned char)(1 << (ui & 7));
		}
	}
	while (*szFormat != ']');

	if (bNot)
	{
		for (ui = 0; ui < 32; ui++)
		{
			auiSet[ui] = (unsigned char)~auiSet[ui];
		}
		auiSet[0] &= 0xFE;  //Never the string's end.
	}
	return szFormat + 1;
}


int vsscanf(const char* szText, const char* szFormat, va_list vaArguments) noexcept
{
	const char*			sz;
	unsigned char		auiSet[32];
	unsigned long long	uiValue;
	double				fValue;
	char*				szDest;
	void*				pv;
	int					iAssigned;
	int					iWidth;
	int					iLength;
	int					iUsed;
	int					iBase;
	bool				bSuppress;
	bool				bConverted;
	bool				bLongDouble;
	char				c;

	sz = szText;
	iAssigned = 0;
	bConverted = false;
	while (*szFormat)
	{
		c = *szFormat++;
		if (ScanIsSpace(c))
		{
			while (ScanIsSpace(*sz))
			{
				sz++;
			}
			continue;
		}
		if (c != '%')
		{
			if (*sz != c)
			{
				break;
			}
			sz++;
			continue;
		}

		bSuppress = false;
		if (*szFormat == '*')
		{
			bSuppress = true;
			szFormat++;
		}
		iWidth = 0;
		while ((*szFormat >= '0') && (*szFormat <= '9'))
		{
			iWidth = iWidth * 10 + (*szFormat - '0');
			szFormat++;
		}
		iLength = SCAN_LENGTH_INT;
		bLongDouble = false;
		if (*szFormat == 'h')
		{
			szFormat++;
			iLength = SCAN_LENGTH_SHORT;
			if (*szFormat == 'h')
			{
				szFormat++;
				iLength = SCAN_LENGTH_CHAR;
			}
		}
		else if (*szFormat == 'l')
		{
			szFormat++;
			iLength = SCAN_LENGTH_LONG;
			if (*szFormat == 'l')
			{
				szFormat++;
				iLength = SCAN_LENGTH_LONG_LONG;
			}
		}
		else if (*szFormat == 'j')
		{
			szFormat++;
			iLength = SCAN_LENGTH_LONG_LONG;
		}
		else if (*szFormat == 'z')
		{
			szFormat++;
			iLength = SCAN_LENGTH_SIZE;
		}
		else if (*szFormat == 't')
		{
			szFormat++;
			iLength = SCAN_LENGTH_PTRDIFF;
		}
		else if (*szFormat == 'L')
		{
			szFormat++;
			bLongDouble = true;
		}

		c = *szFormat;
		if (c == 0)
		{
			break;
		}
		szFormat++;

		if (c == 'n')
		{
			if (!bSuppress)
			{
				ScanStoreInteger(va_arg(vaArguments, void*), iLength, (unsigned long long)(sz - szText));
			}
			continue;
		}
		if (c == '%')
		{
			while (ScanIsSpace(*sz))
			{
				sz++;
			}
			if (*sz != '%')
			{
				break;
			}
			sz++;
			continue;
		}

		//All but c and [ skip the white space before them.  The text ending before a conversion has anything is an
		//input failure: EOF if nothing was converted before it.
		if ((c != 'c') && (c != '['))
		{
			while (ScanIsSpace(*sz))
			{
				sz++;
			}
		}
		if (*sz == 0)
		{
			if (!bConverted)
			{
				return EOF;
			}
			break;
		}

		if ((c == 'd') || (c == 'i') || (c == 'u') || (c == 'o') || (c == 'x') || (c == 'X'))
		{
			iBase = 10;
			if (c == 'i')
			{
				iBase = 0;
			}
			else if (c == 'o')
			{
				iBase = 8;
			}
			else if ((c == 'x') || (c == 'X'))
			{
				iBase = 16;
			}
			iUsed = ScanInteger(sz, (iWidth == 0) ? 0x7FFF : iWidth, iBase, &uiValue);
			if (iUsed == 0)
			{
				break;
			}
			sz += iUsed;
			if (!bSuppress)
			{
				ScanStoreInteger(va_arg(vaArguments, void*), iLength, uiValue);
				iAssigned++;
			}
		}
		else if ((c == 'e') || (c == 'f') || (c == 'g') || (c == 'a') || (c == 'E') || (c == 'F') || (c == 'G') || (c == 'A'))
		{
			iUsed = ScanFloat(sz, (iWidth == 0) ? 0x7FFF : iWidth, &fValue);
			if (iUsed == 0)
			{
				break;
			}
			sz += iUsed;
			if (!bSuppress)
			{
				pv = va_arg(vaArguments, void*);
				if ((iLength == SCAN_LENGTH_LONG) || bLongDouble)
				{
					*(double*)pv = fValue;
				}
				else
				{
					*(float*)pv = (float)fValue;
				}
				iAssigned++;
			}
		}
		else if (c == 'c')
		{
			if (iWidth == 0)
			{
				iWidth = 1;
			}
			iUsed = 0;
			while ((iUsed < iWidth) && (sz[iUsed] != 0))
			{
				iUsed++;
			}
			//Fewer than the width, at the text's end, are stored as they are (as glibc does).
			if (!bSuppress)
			{
				memcpy(va_arg(vaArguments, char*), sz, (size_t)iUsed);
				iAssigned++;
			}
			sz += iUsed;
		}
		else if ((c == 's') || (c == '['))
		{
			if (c == '[')
			{
				szFormat = ScanSet(szFormat, auiSet);
				if (szFormat == NULL)
				{
					break;
				}
			}
			else
			{
				//Everything but white space and the string's end.
				memset(auiSet, 0xFF, 32);
				auiSet[0] = 0xFE;
				auiSet[1] = 0xC1;
				auiSet[4] = 0xFE;
			}
			if (iWidth == 0)
			{
				iWidth = 0x7FFF;
			}
			iUsed = 0;
			while ((iUsed < iWidth) && (auiSet[(unsigned char)sz[iUsed] >> 3] & (1 << ((unsigned char)sz[iUsed] & 7))))
			{
				iUsed++;
			}
			if (iUsed == 0)
			{
				break;
			}
			if (!bSuppress)
			{
				szDest = va_arg(vaArguments, char*);
				memcpy(szDest, sz, (size_t)iUsed);
				szDest[iUsed] = 0;
				iAssigned++;
			}
			sz += iUsed;
		}
		else
		{
			//Not a conversion.
			break;
		}
		bConverted = true;
	}
	return iAssigned;
}


int sscanf(const char* szText, const char* szFormat, ...) noexcept
{
	va_list	vaArguments;
	int		iResult;

	va_start(vaArguments, szFormat);
	iResult = vsscanf(szText, szFormat, vaArguments);
	va_end(vaArguments);
	return iResult;
}

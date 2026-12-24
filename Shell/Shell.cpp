#include <string.h>
#include <time.h>
#include "BaseLib/StringHelper.h"
#include "HCP65User.h"


//\OS\SHELL.EXE: the HCP65's command line, which \OS\INIT.EXE keeps running.  It reads a line from the console
//(KERNAL_STANDARD_INPUT), echoing it, and does what it says: one of the commands below (SHELL_COMMANDS), or else runs
//the program it names.  The commands have their Linux names (ls, cat, cp ...) and paths are written with '/', as
//Linux's are ('\' is taken too): the SD card's FAT paths, which the shell gives the kernal with '\'.  One that doesn't
//start with '/' is from the current directory, which the prompt shows before its '$'.  A program is looked for as
//given, then in \OS, with ".EXE" added if it has no extension; the rest of the line is its arguments, as typed
//(HCP65User.h's SKernalCommandLine: the program splits them into its argv, double quotes keeping spaces in a word).
//"exit" ends the shell, and INIT.EXE starts it again.  It gives the kernal the time zone kept in SHELL_ZONE_PATH
//as it starts (date -zone writes it), so local times are right after a reset.
#define SHELL_LINE_LENGTH		128
#define SHELL_PATH_LENGTH		128
#define SHELL_MAX_WORDS			8
#define SHELL_READ_SIZE			256			//What cat moves at a time.
#define SHELL_OUTPUT_SIZE		256			//The most kept before it is sent to the console.
#define SHELL_COPY_SIZE			0x8000		//The largest file copy copies.
#define SHELL_SIZE_WIDTH		10			//ls's sizes.
#define SHELL_DATE_WIDTH		18			//ls -l's dates, "2026-12-11 14:35" and two spaces.
#define SHELL_VOLUME_WIDTH		8			//df's card names, "/SD1.1" and spaces.
#define SHELL_SPACE_WIDTH		11			//df's sizes in KB (a 2TB card is 2,147,483,648KB).
#define SHELL_PROGRAM_DIRECTORY	"\\OS\\"
#define SHELL_VERSION			"HCP65 shell 1"
#define SHELL_ZONE_PATH			"\\OS\\CLOCK.TXT"	//The zone's minutes ahead of UTC, as text.

#define SHELL_KEY_ENTER			'\r'
#define SHELL_KEY_NEW_LINE		'\n'
#define SHELL_KEY_BACKSPACE		0x08
#define SHELL_KEY_DELETE		0x7F
#define SHELL_KEY_CANCEL		0x03		//Ctrl-C: the line is dropped.
#define SHELL_KEY_ESCAPE		0x1B		//A terminal's escape sequence (an arrow key): skipped.
#define SHELL_MAX_JOBS			8			//The jobs started with & that jobs lists at once.


typedef bool	(*ShellCommandFunction)(uint16 uiWords, char** aszWords);


struct SShellCommand
{
	const char*				szName;
	ShellCommandFunction	fCommand;
	const char*				szHelp;
};


//A program started with &.  The shell keeps its own list, as a job may run on any processor of the Full Mainboard,
//and a processor lists only its own programs.
struct SShellJob
{
	uint16	uiProgram;		//Its ID (with its processor), 0 if the entry is free.
	char	szPath[SHELL_PATH_LENGTH];
};


char	gszShellDirectory[SHELL_PATH_LENGTH];	//The current directory as FAT has it: "\" or "\NAME\NAME", no '\' at the end.
uint8	gauiShellBuffer[SHELL_COPY_SIZE];
char	gacShellOutput[SHELL_OUTPUT_SIZE];		//What is written and not yet sent to the console.
uint16	guiShellOutput;
SShellJob	gasShellJobs[SHELL_MAX_JOBS];

//The days and months, as date writes them.
static const char* const	gaszShellDays[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char* const	gaszShellMonths[12] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };


//////////////////////////////////////////////////////////////////////////
//
// The console's output: what ShellWriteBytes has kept, sent.
//
//////////////////////////////////////////////////////////////////////////
static void ShellFlush(void)
{
	if (guiShellOutput > 0)
	{
		KernalDeviceWrite(KERNAL_STANDARD_OUTPUT, 0, gacShellOutput, guiShellOutput, NULL);
		guiShellOutput = 0;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Bytes for the console, kept until a line of them ends (or there are
// SHELL_OUTPUT_SIZE): a call to the kernal for a line, not for each
// character of it.  ShellFlush sends what there is.
//
//////////////////////////////////////////////////////////////////////////
static void ShellWriteBytes(const void* pvBytes, uint32 uiLength)
{
	const char*	pc;
	uint32		i;

	pc = (const char*)pvBytes;
	for (i = 0; i < uiLength; i++)
	{
		gacShellOutput[guiShellOutput++] = pc[i];
		if ((pc[i] == '\n') || (guiShellOutput == SHELL_OUTPUT_SIZE))
		{
			ShellFlush();
		}
	}
}


static void ShellWrite(const char* szText)
{
	ShellWriteBytes(szText, (uint32)strlen(szText));
}


static void ShellWriteChar(char c)
{
	ShellWriteBytes(&c, 1);
}


//////////////////////////////////////////////////////////////////////////
//
// A FAT path as the shell shows it: with '/' for each '\'.
//
//////////////////////////////////////////////////////////////////////////
static void ShellWritePath(const char* szPath)
{
	for (; *szPath; szPath++)
	{
		ShellWriteChar((*szPath == '\\') ? '/' : *szPath);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether c separates a path's parts as it is typed: '/', or FAT's '\'.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellIsSeparator(char c)
{
	return (c == '/') || (c == '\\');
}


//////////////////////////////////////////////////////////////////////////
//
// uiValue in decimal, right aligned in at least uiWidth characters.
//
//////////////////////////////////////////////////////////////////////////
static void ShellWriteNumber(uint32 uiValue, uint16 uiWidth)
{
	char	sz[12];
	uint16	uiLength;
	uint16	i;

	uiLength = 0;
	do
	{
		sz[uiLength++] = (char)('0' + (uiValue % 10));
		uiValue /= 10;
	}
	while (uiValue != 0);
	for (i = uiLength; i < uiWidth; i++)
	{
		ShellWriteChar(' ');
	}
	while (uiLength > 0)
	{
		ShellWriteChar(sz[--uiLength]);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// szText in at least uiWidth characters, padded after.
//
//////////////////////////////////////////////////////////////////////////
static void ShellWritePadded(const char* szText, uint16 uiWidth)
{
	uint16	uiLength;

	ShellWrite(szText);
	for (uiLength = (uint16)strlen(szText); uiLength < uiWidth; uiLength++)
	{
		ShellWriteChar(' ');
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The next byte typed, sleeping until there is one.
//
//////////////////////////////////////////////////////////////////////////
static char ShellReadChar(void)
{
	uint32	uiDone;
	char	c;

	ShellFlush();
	for (;;)
	{
		uiDone = 0;
		KernalDeviceRead(KERNAL_STANDARD_INPUT, 0, &c, 1, &uiDone);
		if (uiDone == 1)
		{
			return c;
		}
		KernalDeviceWait(KERNAL_STANDARD_INPUT, KERNAL_CONSOLE_WAIT_INPUT, KERNAL_DEVICE_TICKS_PER_SECOND);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A line typed, shown as it is typed, into szLine (SHELL_LINE_LENGTH).
// Backspace takes back the last character; Ctrl-C drops the line.
//
//////////////////////////////////////////////////////////////////////////
static void ShellReadLine(char* szLine)
{
	uint16	uiLength;
	char	c;

	uiLength = 0;
	for (;;)
	{
		c = ShellReadChar();
		if ((c == SHELL_KEY_ENTER) || (c == SHELL_KEY_NEW_LINE))
		{
			ShellWriteChar('\n');
			break;
		}
		else if ((c == SHELL_KEY_BACKSPACE) || (c == SHELL_KEY_DELETE))
		{
			if (uiLength > 0)
			{
				uiLength--;
				ShellWrite("\b \b");
			}
		}
		else if (c == SHELL_KEY_CANCEL)
		{
			ShellWrite("^C\n");
			uiLength = 0;
			break;
		}
		else if (c == SHELL_KEY_ESCAPE)
		{
			//ESC [ then anything up to a letter.
			c = ShellReadChar();
			if (c == '[')
			{
				do
				{
					c = ShellReadChar();
				}
				while (!(((c >= 'A') && (c <= 'Z')) || ((c >= 'a') && (c <= 'z')) || (c == '~')));
			}
		}
		else if ((((uint8)c >= 0x20) && ((uint8)c < 0x7F)) || ((uint8)c >= 0xA0))
		{
			if (uiLength < SHELL_LINE_LENGTH - 1)
			{
				szLine[uiLength++] = c;
				ShellWriteChar(c);
			}
		}
	}
	szLine[uiLength] = '\0';
}


//////////////////////////////////////////////////////////////////////////
//
// szLine's words, split at spaces, into aszWords (SHELL_MAX_WORDS): the
// spaces become '\0'.  Returns how many.
//
//////////////////////////////////////////////////////////////////////////
static uint16 ShellSplit(char* szLine, char** aszWords)
{
	uint16	uiWords;

	uiWords = 0;
	for (;;)
	{
		while ((*szLine == ' ') || (*szLine == '\t'))
		{
			*szLine++ = '\0';
		}
		if ((*szLine == '\0') || (uiWords == SHELL_MAX_WORDS))
		{
			return uiWords;
		}
		aszWords[uiWords++] = szLine;
		while ((*szLine != '\0') && (*szLine != ' ') && (*szLine != '\t'))
		{
			szLine++;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// szName as a full FAT path in szPath (SHELL_PATH_LENGTH): from the
// current directory unless it starts with '/', its parts joined with '\',
// and with "." and ".." taken out.
// False if it is too long.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellMakePath(const char* szName, char* szPath)
{
	char		szJoined[SHELL_PATH_LENGTH * 2];
	const char*	szPart;
	uint16		uiPartLength;
	uint16		uiLength;

	szJoined[0] = '\0';
	if (!ShellIsSeparator(szName[0]))
	{
		//noinspection UnboundedFormat: the current directory is half szJoined's length at most.
		strcpy(szJoined, gszShellDirectory);
		strcat(szJoined, "\\");
	}
	if (strlen(szJoined) + strlen(szName) >= sizeof(szJoined))
	{
		return false;
	}
	//noinspection UnboundedFormat: the two lengths are tested just above.
	strcat(szJoined, szName);

	//Each part between '\'s onto the path, which never ends in '\' (but is "\" for the root).
	uiLength = 0;
	szPart = szJoined;
	for (;;)
	{
		while (ShellIsSeparator(*szPart))
		{
			szPart++;
		}
		if (*szPart == '\0')
		{
			break;
		}
		uiPartLength = 0;
		while ((szPart[uiPartLength] != '\0') && !ShellIsSeparator(szPart[uiPartLength]))
		{
			uiPartLength++;
		}
		if ((uiPartLength == 1) && (szPart[0] == '.'))
		{
		}
		else if ((uiPartLength == 2) && (szPart[0] == '.') && (szPart[1] == '.'))
		{
			while ((uiLength > 0) && (szPath[uiLength - 1] != '\\'))
			{
				uiLength--;
			}
			if (uiLength > 0)
			{
				uiLength--;
			}
		}
		else
		{
			if (uiLength + 1 + uiPartLength >= SHELL_PATH_LENGTH)
			{
				return false;
			}
			szPath[uiLength++] = '\\';
			memcpy(&szPath[uiLength], szPart, uiPartLength);
			uiLength += uiPartLength;
		}
		szPart += uiPartLength;
	}
	if (uiLength == 0)
	{
		szPath[uiLength++] = '\\';
	}
	szPath[uiLength] = '\0';
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The path of szName, or a message saying it can't be had.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellPathOf(const char* szName, char* szPath)
{
	if (!ShellMakePath(szName, szPath))
	{
		ShellWrite("That path is too long.\n");
		return false;
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the shell's command was given at least uiNeeded words after its
// name; if not, how it is used.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellNeeds(uint16 uiWords, uint16 uiNeeded, const char* szUsage)
{
	if (uiWords > uiNeeded)
	{
		return true;
	}
	ShellWrite("Use: ");
	ShellWrite(szUsage);
	ShellWriteChar('\n');
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the directory szPath is there.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellIsDirectory(const char* szPath)
{
	SKernalDirectoryEntry	sEntry;
	uint16					uiResult;

	uiResult = KernalDirectoryEntry(szPath, 0, &sEntry);
	return (uiResult == KERNAL_RESULT_SUCCESS) || (uiResult == KERNAL_RESULT_END);
}


static bool ShellHelp(uint16 uiWords, char** aszWords);


//////////////////////////////////////////////////////////////////////////
//
// uiValue (0 to 99) in two digits.
//
//////////////////////////////////////////////////////////////////////////
static void ShellWriteTwo(uint16 uiValue)
{
	ShellWriteChar((char)('0' + uiValue / 10));
	ShellWriteChar((char)('0' + uiValue % 10));
}


//////////////////////////////////////////////////////////////////////////
//
// An entry's FAT date and time (SKernalDirectoryEntry's) as
// "2026-12-11 14:35  ", or spaces if it has none.
//
//////////////////////////////////////////////////////////////////////////
static void ShellWriteFileDate(uint16 uiDate, uint16 uiTime)
{
	if (uiDate == 0)
	{
		ShellWritePadded("", SHELL_DATE_WIDTH);
		return;
	}
	ShellWriteNumber(KERNAL_FILE_YEAR(uiDate), 4);
	ShellWriteChar('-');
	ShellWriteTwo(KERNAL_FILE_MONTH(uiDate));
	ShellWriteChar('-');
	ShellWriteTwo(KERNAL_FILE_DAY(uiDate));
	ShellWriteChar(' ');
	ShellWriteTwo(KERNAL_FILE_HOUR(uiTime));
	ShellWriteChar(':');
	ShellWriteTwo(KERNAL_FILE_MINUTE(uiTime));
	ShellWrite("  ");
}


//////////////////////////////////////////////////////////////////////////
//
// ls [-l] [path]: the directory's entries, a file's size before its name
// and a directory's name with a '/' after it.  With -l each starts with
// when it was last written (made, for a directory, which FAT doesn't
// date when it changes), in the time of the machine that wrote it; a
// card (in the root's listing, after its own entries) has no date.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellLs(uint16 uiWords, char** aszWords)
{
	SKernalDirectoryEntry	sEntry;
	char					szPath[SHELL_PATH_LENGTH];
	uint16					uiIndex;
	uint16					uiResult;
	uint16					uiFirst;
	bool					bLong;

	bLong = (uiWords > 1) && (StringCompare(aszWords[1], "-l") == 0);
	uiFirst = bLong ? 2 : 1;
	if (!ShellPathOf((uiWords > uiFirst) ? aszWords[uiFirst] : ".", szPath))
	{
		return true;
	}
	for (uiIndex = 0;; uiIndex++)
	{
		uiResult = KernalDirectoryEntry(szPath, uiIndex, &sEntry);
		if (uiResult != KERNAL_RESULT_SUCCESS)
		{
			break;
		}
		if (bLong && (sEntry.uiModifyDate != 0))
		{
			ShellWriteFileDate(sEntry.uiModifyDate, sEntry.uiModifyTime);
		}
		else if (bLong)
		{
			ShellWriteFileDate(sEntry.uiCreateDate, sEntry.uiCreateTime);
		}
		if (sEntry.uiAttributes & KERNAL_FILE_DIRECTORY)
		{
			ShellWritePadded("", SHELL_SIZE_WIDTH + 2);
			ShellWrite(sEntry.szName);
			ShellWriteChar('/');
		}
		else
		{
			ShellWriteNumber(sEntry.uiSize, SHELL_SIZE_WIDTH);
			ShellWrite("  ");
			ShellWrite(sEntry.szName);
		}
		ShellWriteChar('\n');
	}
	if (uiResult != KERNAL_RESULT_END)
	{
		ShellWrite("ls: ");
		ShellWritePath(szPath);
		ShellWrite(" isn't a directory.\n");
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// cd [path]: the current directory changed, to the root without a path.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellCd(uint16 uiWords, char** aszWords)
{
	char	szPath[SHELL_PATH_LENGTH];

	if (!ShellPathOf((uiWords > 1) ? aszWords[1] : "\\", szPath))
	{
		return true;
	}
	if (!ShellIsDirectory(szPath))
	{
		ShellWrite("cd: ");
		ShellWritePath(szPath);
		ShellWrite(" isn't a directory.\n");
		return true;
	}
	//noinspection UnboundedFormat: both are SHELL_PATH_LENGTH.
	strcpy(gszShellDirectory, szPath);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// pwd: the current directory.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellPwd(uint16 uiWords, char** aszWords)
{
	ShellWritePath(gszShellDirectory);
	ShellWriteChar('\n');
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Why something couldn't be done to the file szPath: it is in use (a
// program has it open), or szFailed after its name.
//
//////////////////////////////////////////////////////////////////////////
static void ShellWriteFileFailed(const char* szPath, uint16 uiResult, const char* szFailed)
{
	ShellWritePath(szPath);
	ShellWrite((uiResult == KERNAL_RESULT_IN_USE) ? " is in use.\n" : szFailed);
}


//////////////////////////////////////////////////////////////////////////
//
// cat file: the file's bytes, to the console.  An empty file is read too:
// one a program is writing may have none on the card yet, and is in use.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellCat(uint16 uiWords, char** aszWords)
{
	char	szPath[SHELL_PATH_LENGTH];
	uint32	uiSize;
	uint32	uiOffset;
	uint32	uiChunk;
	uint16	uiResult;

	if (!ShellNeeds(uiWords, 1, "cat <file>") || !ShellPathOf(aszWords[1], szPath))
	{
		return true;
	}
	uiSize = KernalFileSize(szPath);
	if (uiSize == KERNAL_FILE_NOT_FOUND)
	{
		ShellWritePath(szPath);
		ShellWrite(" isn't there.\n");
		return true;
	}
	uiOffset = 0;
	do
	{
		uiChunk = ((uiSize - uiOffset) < SHELL_READ_SIZE) ? (uiSize - uiOffset) : SHELL_READ_SIZE;
		uiResult = KernalFileRead(szPath, uiOffset, gauiShellBuffer, uiChunk);
		if (uiResult != KERNAL_RESULT_SUCCESS)
		{
			if (uiOffset > 0)
			{
				ShellWriteChar('\n');
			}
			ShellWriteFileFailed(szPath, uiResult, " couldn't be read.\n");
			return true;
		}
		ShellWriteBytes(gauiShellBuffer, uiChunk);
		uiOffset += uiChunk;
	}
	while (uiOffset < uiSize);
	if ((uiSize > 0) && (gauiShellBuffer[uiChunk - 1] != '\n'))
	{
		ShellWriteChar('\n');
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// cp from to: a file of up to SHELL_COPY_SIZE bytes, replacing to if it
// is there.  An empty one is read too, as cat does.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellCp(uint16 uiWords, char** aszWords)
{
	char	szFrom[SHELL_PATH_LENGTH];
	char	szTo[SHELL_PATH_LENGTH];
	uint32	uiSize;
	uint16	uiResult;

	if (!ShellNeeds(uiWords, 2, "cp <from> <to>") || !ShellPathOf(aszWords[1], szFrom) || !ShellPathOf(aszWords[2], szTo))
	{
		return true;
	}
	uiSize = KernalFileSize(szFrom);
	if (uiSize == KERNAL_FILE_NOT_FOUND)
	{
		ShellWritePath(szFrom);
		ShellWrite(" isn't there.\n");
		return true;
	}
	if (uiSize > SHELL_COPY_SIZE)
	{
		ShellWrite("It is too big to copy.\n");
		return true;
	}
	uiResult = KernalFileRead(szFrom, 0, gauiShellBuffer, uiSize);
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		ShellWriteFileFailed(szFrom, uiResult, " couldn't be read.\n");
		return true;
	}
	uiResult = KernalFileWrite(szTo, gauiShellBuffer, uiSize);
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		ShellWriteFileFailed(szTo, uiResult, " couldn't be written.\n");
		return true;
	}
	ShellWriteNumber(uiSize, 0);
	ShellWrite(" bytes copied.\n");
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// rm file.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellRm(uint16 uiWords, char** aszWords)
{
	char	szPath[SHELL_PATH_LENGTH];
	uint16	uiResult;

	if (!ShellNeeds(uiWords, 1, "rm <file>") || !ShellPathOf(aszWords[1], szPath))
	{
		return true;
	}
	uiResult = KernalFileDelete(szPath);
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		ShellWriteFileFailed(szPath, uiResult, " couldn't be deleted.\n");
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// mkdir directory.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellMkdir(uint16 uiWords, char** aszWords)
{
	char	szPath[SHELL_PATH_LENGTH];

	if (!ShellNeeds(uiWords, 1, "mkdir <directory>") || !ShellPathOf(aszWords[1], szPath))
	{
		return true;
	}
	if (KernalMakeDirectory(szPath) != KERNAL_RESULT_SUCCESS)
	{
		ShellWritePath(szPath);
		ShellWrite(" couldn't be made.\n");
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// What a call on the card szPath (umount's, mkfs's) came to: szDone after
// the card's name, or why szCommand failed (szFailed after its name if it
// couldn't be written).
//
//////////////////////////////////////////////////////////////////////////
static void ShellWriteCardResult(const char* szCommand, const char* szPath, uint16 uiResult, const char* szFailed, const char* szDone)
{
	if (uiResult == KERNAL_RESULT_SUCCESS)
	{
		ShellWritePath(szPath);
		ShellWrite(szDone);
		return;
	}
	ShellWrite(szCommand);
	if (uiResult == KERNAL_RESULT_IN_USE)
	{
		ShellWrite(": a file on ");
		ShellWritePath(szPath);
		ShellWrite(" is open.\n");
	}
	else
	{
		ShellWrite(": ");
		ShellWritePath(szPath);
		ShellWrite((uiResult == KERNAL_RESULT_NOT_FOUND) ? " isn't a card.\n" : szFailed);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// umount card: lets the card (/sdn, or /sdb.n on a later SD Card Board)
// go, so it can be taken out.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellUmount(uint16 uiWords, char** aszWords)
{
	char	szPath[SHELL_PATH_LENGTH];

	if (ShellNeeds(uiWords, 1, "umount <card>") && ShellPathOf(aszWords[1], szPath))
	{
		ShellWriteCardResult("umount", szPath, KernalUnmount(szPath), " couldn't be written.\n", " can be taken out.\n");
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// uiClusters clusters of uiClusterSize bytes, in KB, right aligned in at
// least uiWidth characters.  Without overflowing: a cluster is half a KB
// or whole KBs.
//
//////////////////////////////////////////////////////////////////////////
static void ShellWriteClustersKB(uint32 uiClusters, uint32 uiClusterSize, uint16 uiWidth)
{
	ShellWriteNumber((uiClusterSize >= 1024) ? uiClusters * (uiClusterSize >> 10) : uiClusters >> 1, uiWidth);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the card szPath may be formatted: asks, showing its label and
// what is used, if it has a volume.  Without asking if it has none, or if
// szPath isn't a card's name, as KernalFormat refuses it.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellMayFormat(const char* szPath)
{
	SKernalVolumeInfo	sInfo;
	char				szAnswer[SHELL_LINE_LENGTH];
	uint16				uiResult;

	if (strchr(&szPath[1], '\\') != NULL)
	{
		return true;
	}
	uiResult = KernalVolumeInfo(szPath, 0, &sInfo);
	if ((uiResult == KERNAL_RESULT_NOT_FOUND) || ((uiResult == KERNAL_RESULT_SUCCESS) && (sInfo.szName[0] == '\0')))
	{
		return true;
	}

	ShellWritePath(szPath);
	if (uiResult == KERNAL_RESULT_SUCCESS)
	{
		ShellWrite(sInfo.szLabel[0] ? " is labelled " : " has no label");
		ShellWrite(sInfo.szLabel);
		ShellWrite(" and has ");
		ShellWriteClustersKB(sInfo.uiClusters - sInfo.uiFreeClusters, sInfo.uiClusterSize, 0);
		ShellWrite(" KB used.\n");
	}
	else
	{
		ShellWrite(" has a volume, but its FAT couldn't be read.\n");
	}
	ShellWrite("Format it, losing what is on it? (y/n) ");
	ShellReadLine(szAnswer);
	return (szAnswer[0] == 'y') || (szAnswer[0] == 'Y');
}


//////////////////////////////////////////////////////////////////////////
//
// mkfs [-y] card [label]: formats the card (/sdn, or /sdb.n), so
// everything on it is gone; FAT keeps the label in capitals.  Asks first
// if the card has a volume, unless given -y.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellMkfs(uint16 uiWords, char** aszWords)
{
	char	szPath[SHELL_PATH_LENGTH];
	char*	szLabel;
	uint16	uiFirst;

	//noinspection HouseCalls: the shell is a Libc65 program without BaseLib's headers, and uses strcmp throughout.
	uiFirst = ((uiWords > 1) && (StringCompare(aszWords[1], "-y") == 0)) ? 2 : 1;
	if (!ShellNeeds(uiWords, uiFirst, "mkfs [-y] <card> [label]") || !ShellPathOf(aszWords[uiFirst], szPath))
	{
		return true;
	}
	szLabel = (uiWords > uiFirst + 1) ? aszWords[uiFirst + 1] : NULL;
	if (szLabel && (strlen(szLabel) >= KERNAL_VOLUME_LABEL_LENGTH))
	{
		ShellWrite("mkfs: a label is 11 characters at most.\n");
		return true;
	}
	if ((uiFirst == 1) && !ShellMayFormat(szPath))
	{
		ShellWritePath(szPath);
		ShellWrite(" is left as it was.\n");
		return true;
	}
	ShellWriteCardResult("mkfs", szPath, KernalFormat(szPath, szLabel), " couldn't be formatted.\n", " is formatted.\n");
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A volume's line of df: its path, size, used and free space, and label.
//
//////////////////////////////////////////////////////////////////////////
static void ShellWriteVolume(SKernalVolumeInfo* psInfo)
{
	ShellWriteChar('/');
	ShellWritePadded(psInfo->szName, SHELL_VOLUME_WIDTH - 1);
	ShellWriteClustersKB(psInfo->uiClusters, psInfo->uiClusterSize, SHELL_SPACE_WIDTH);
	ShellWriteClustersKB(psInfo->uiClusters - psInfo->uiFreeClusters, psInfo->uiClusterSize, SHELL_SPACE_WIDTH);
	ShellWriteClustersKB(psInfo->uiFreeClusters, psInfo->uiClusterSize, SHELL_SPACE_WIDTH);
	ShellWrite("  ");
	ShellWrite(psInfo->szLabel);
	ShellWriteChar('\n');
}


//////////////////////////////////////////////////////////////////////////
//
// df [path]: each volume (the system card, /, then each card in it), or
// the one path is on: its size, what is used and what is free, in KB.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellDf(uint16 uiWords, char** aszWords)
{
	char				szPath[SHELL_PATH_LENGTH];
	SKernalVolumeInfo	sInfo;
	uint16				uiResult;
	uint16				i;

	if ((uiWords > 1) && !ShellPathOf(aszWords[1], szPath))
	{
		return true;
	}
	ShellWrite("Card        Size KB    Used KB    Free KB  Label\n");
	if (uiWords > 1)
	{
		uiResult = KernalVolumeInfo(szPath, 0, &sInfo);
		if (uiResult == KERNAL_RESULT_NOT_FOUND)
		{
			ShellWrite("df: ");
			ShellWritePath(szPath);
			ShellWrite(" isn't on a card.\n");
			return true;
		}
		if (uiResult == KERNAL_RESULT_SUCCESS)
		{
			ShellWriteVolume(&sInfo);
		}
	}
	else
	{
		for (i = 0; (uiResult = KernalVolumeInfo(NULL, i, &sInfo)) == KERNAL_RESULT_SUCCESS; i++)
		{
			ShellWriteVolume(&sInfo);
		}
	}
	if ((uiResult != KERNAL_RESULT_SUCCESS) && (uiResult != KERNAL_RESULT_END))
	{
		ShellWrite("df: a card's FAT couldn't be read.\n");
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// lsdev: each board in the device sockets, and its driver.  On Mainboard
// Full a satellite's board's socket is its processor, a colon and the
// socket (1:16).
//
//////////////////////////////////////////////////////////////////////////
static bool ShellLsdev(uint16 uiWords, char** aszWords)
{
	SKernalDeviceInfo	sInfo;
	uint16				uiIndex;

	ShellWrite("Socket  Board                 Driver        Units\n");
	for (uiIndex = 0; KernalDeviceInfo(uiIndex, &sInfo) == KERNAL_DEVICE_SUCCESS; uiIndex++)
	{
		if ((sInfo.uiSlot >> KERNAL_DEVICE_PROCESSOR_SHIFT) != 0)
		{
			ShellWriteNumber(sInfo.uiSlot >> KERNAL_DEVICE_PROCESSOR_SHIFT, 3);
			ShellWriteChar(':');
			ShellWriteNumber(sInfo.uiSlot & KERNAL_DEVICE_SOCKET_MASK, 2);
		}
		else
		{
			ShellWriteNumber(sInfo.uiSlot, 6);
		}
		ShellWrite("  ");
		ShellWritePadded(sInfo.szName, 22);
		ShellWritePadded((sInfo.uiNumUnits == 0) ? "-" : (sInfo.szDriverFile[0] ? sInfo.szDriverFile : "built in"), 12);
		ShellWriteNumber(sInfo.uiNumUnits, 7);
		if (sInfo.uiOpen)
		{
			ShellWrite("  open");
		}
		ShellWriteChar('\n');
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// lsmod: each driver file loaded, and the boards it drives.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellLsmod(uint16 uiWords, char** aszWords)
{
	SKernalDeviceInfo	sInfo;
	SKernalDeviceInfo	sOther;
	uint16				uiIndex;
	uint16				uiOther;
	uint16				uiBoards;
	bool				bShown;

	for (uiIndex = 0; KernalDeviceInfo(uiIndex, &sInfo) == KERNAL_DEVICE_SUCCESS; uiIndex++)
	{
		if ((sInfo.uiNumUnits == 0) || (sInfo.szDriverFile[0] == '\0'))
		{
			continue;
		}

		//Once, for the first board that names it.
		bShown = false;
		for (uiOther = 0; uiOther < uiIndex; uiOther++)
		{
			if ((KernalDeviceInfo(uiOther, &sOther) == KERNAL_DEVICE_SUCCESS) && (sOther.uiNumUnits != 0) && (StringCompare(sOther.szDriverFile, sInfo.szDriverFile) == 0))
			{
				bShown = true;
			}
		}
		if (bShown)
		{
			continue;
		}
		uiBoards = 0;
		for (uiOther = uiIndex; KernalDeviceInfo(uiOther, &sOther) == KERNAL_DEVICE_SUCCESS; uiOther++)
		{
			if ((sOther.uiNumUnits != 0) && (StringCompare(sOther.szDriverFile, sInfo.szDriverFile) == 0))
			{
				uiBoards++;
			}
		}
		ShellWritePadded(sInfo.szDriverFile, 14);
		ShellWrite(sInfo.szName);
		if (uiBoards > 1)
		{
			ShellWrite(" x ");
			ShellWriteNumber(uiBoards, 0);
		}
		ShellWriteChar('\n');
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// free: main memory and the kernal's heap.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellFree(uint16 uiWords, char** aszWords)
{
	SKernalMemoryInfo	sInfo;

	if (KernalMemoryInfo(&sInfo) != KERNAL_RESULT_SUCCESS)
	{
		ShellWrite("The kernal didn't say.\n");
		return true;
	}
	ShellWrite("Main memory      ");
	ShellWriteNumber(sInfo.uiMainBanks * 64, 6);
	ShellWrite("KB (");
	ShellWriteNumber(sInfo.uiMainBanks, 0);
	ShellWrite(" banks)\nFor programs     ");
	ShellWriteNumber(sInfo.uiProcessBanks * 64, 6);
	ShellWrite("KB, ");
	ShellWriteNumber(sInfo.uiFreeBanks * 64, 0);
	if (sInfo.uiLowBanks > 0)
	{
		ShellWrite("KB free\nLow banks        ");
		ShellWriteNumber(sInfo.uiLowBanks * 64, 6);
		ShellWrite("KB, ");
		ShellWriteNumber(sInfo.uiFreeLowBanks * 64, 0);
	}
	ShellWrite("KB free\nKernal heap      ");
	ShellWriteNumber(sInfo.uiHeapUsed, 6);
	ShellWrite(" of ");
	ShellWriteNumber(sInfo.uiHeapSize, 0);
	ShellWrite(" bytes used\n");
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// mode [n]: the console's size, or its video mode (KERNAL_CONSOLE_MODE_*:
// 0 640x480, 1 800x600, 2 1024x768).
//
//////////////////////////////////////////////////////////////////////////
static bool ShellMode(uint16 uiWords, char** aszWords)
{
	uint32	uiColumns;
	uint32	uiRows;
	uint32	uiMode;
	char*	pc;

	if (uiWords > 1)
	{
		uiMode = 0;
		for (pc = aszWords[1]; (*pc >= '0') && (*pc <= '9'); pc++)
		{
			uiMode = uiMode * 10 + (uint32)(*pc - '0');
		}
		if ((*pc != '\0') || (KernalDeviceControl(KERNAL_STANDARD_OUTPUT, KERNAL_CONSOLE_SET_MODE, uiMode, NULL) != KERNAL_DEVICE_SUCCESS))
		{
			ShellWrite("The console hasn't that mode (0 640x480, 1 800x600, 2 1024x768 on the Video Board).\n");
			return true;
		}
	}
	uiColumns = 0;
	uiRows = 0;
	KernalDeviceControl(KERNAL_STANDARD_OUTPUT, KERNAL_CONSOLE_GET_COLUMNS, 0, &uiColumns);
	KernalDeviceControl(KERNAL_STANDARD_OUTPUT, KERNAL_CONSOLE_GET_ROWS, 0, &uiRows);
	ShellWriteNumber(uiColumns, 0);
	ShellWrite(" columns, ");
	ShellWriteNumber(uiRows, 0);
	ShellWrite(" rows\n");
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static bool ShellClear(uint16 uiWords, char** aszWords)
{
	ShellFlush();
	KernalDeviceControl(KERNAL_STANDARD_OUTPUT, KERNAL_CONSOLE_CLEAR, 0, NULL);
	return true;
}


static bool ShellUname(uint16 uiWords, char** aszWords)
{
	ShellWrite(SHELL_VERSION "\n");
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The number szWord, 0 if it isn't one.
//
//////////////////////////////////////////////////////////////////////////
static uint16 ShellNumber(const char* szWord)
{
	uint16	uiNumber;

	uiNumber = 0;
	for (; (*szWord >= '0') && (*szWord <= '9'); szWord++)
	{
		uiNumber = (uint16)(uiNumber * 10 + (*szWord - '0'));
	}
	return uiNumber;
}


//////////////////////////////////////////////////////////////////////////
//
// The minutes ahead of UTC in szWord ("120", "+120" or "-300") into
// *piMinutes.  False if it isn't one, or is outside KERNAL_ZONE_MIN to
// KERNAL_ZONE_MAX.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellZoneOf(const char* szWord, int16* piMinutes)
{
	bool	bMinus;
	int16	iMinutes;
	uint16	uiDigits;

	bMinus = (*szWord == '-');
	if ((*szWord == '-') || (*szWord == '+'))
	{
		szWord++;
	}
	iMinutes = (int16)ShellNumber(szWord);
	for (uiDigits = 0; (*szWord >= '0') && (*szWord <= '9'); uiDigits++)
	{
		szWord++;
	}
	if ((uiDigits == 0) || (uiDigits > 3) || ((*szWord != '\0') && (*szWord != '\r') && (*szWord != '\n')))
	{
		return false;
	}
	*piMinutes = bMinus ? (int16)-iMinutes : iMinutes;
	return (*piMinutes >= KERNAL_ZONE_MIN) && (*piMinutes <= KERNAL_ZONE_MAX);
}


//////////////////////////////////////////////////////////////////////////
//
// uiDigits digits from *pszText, then cSeparator (unless it is 0), into
// *piValue; *pszText moves past them.  False if they aren't there.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellDigits(const char** pszText, uint16 uiDigits, char cSeparator, int* piValue)
{
	const char*	sz;
	uint16		i;

	sz = *pszText;
	*piValue = 0;
	for (i = 0; i < uiDigits; i++, sz++)
	{
		if ((*sz < '0') || (*sz > '9'))
		{
			return false;
		}
		*piValue = *piValue * 10 + (*sz - '0');
	}
	if (cSeparator != 0)
	{
		if (*sz != cSeparator)
		{
			return false;
		}
		sz++;
	}
	*pszText = sz;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The zone, as UTC+02:00.
//
//////////////////////////////////////////////////////////////////////////
static void ShellWriteZone(int16 iMinutes)
{
	ShellWrite("UTC");
	ShellWriteChar((iMinutes < 0) ? '-' : '+');
	if (iMinutes < 0)
	{
		iMinutes = (int16)-iMinutes;
	}
	ShellWriteTwo((uint16)(iMinutes / 60));
	ShellWriteChar(':');
	ShellWriteTwo((uint16)(iMinutes % 60));
}


//////////////////////////////////////////////////////////////////////////
//
// date -zone [minutes]: the zone, or sets it (the minutes ahead of UTC)
// and keeps it in SHELL_ZONE_PATH.
//
//////////////////////////////////////////////////////////////////////////
static void ShellDateZone(uint16 uiWords, char** aszWords)
{
	char	szZone[8];
	int16	iMinutes;
	uint16	uiMinutes;

	if (uiWords == 2)
	{
		KernalGetZone(&iMinutes);
		ShellWriteZone(iMinutes);
		ShellWriteChar('\n');
		return;
	}
	if (!ShellZoneOf(aszWords[2], &iMinutes))
	{
		ShellWrite("date: the zone is the minutes ahead of UTC, -720 to +840.\n");
		return;
	}
	KernalSetZone(iMinutes);
	uiMinutes = (uint16)((iMinutes < 0) ? -iMinutes : iMinutes);
	szZone[0] = (iMinutes < 0) ? '-' : '+';
	szZone[1] = (char)('0' + uiMinutes / 100);
	szZone[2] = (char)('0' + uiMinutes / 10 % 10);
	szZone[3] = (char)('0' + uiMinutes % 10);
	szZone[4] = '\n';
	if (KernalFileWrite(SHELL_ZONE_PATH, szZone, 5) != KERNAL_RESULT_SUCCESS)
	{
		ShellWrite("date: the zone couldn't be kept in " SHELL_ZONE_PATH ".\n");
	}
}


//////////////////////////////////////////////////////////////////////////
//
// date YYYY-MM-DD hh:mm:ss: sets the clock to that local time.  False,
// having said why, if it isn't set.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellDateSet(uint16 uiWords, char** aszWords)
{
	struct tm	sTime;
	time_t		tTime;
	const char*	szDate;
	const char*	szTime;
	uint16		uiResult;
	int			iDay;

	memset(&sTime, 0, sizeof(struct tm));
	szDate = aszWords[1];
	szTime = (uiWords == 3) ? aszWords[2] : "";
	if ((uiWords != 3) ||
		!ShellDigits(&szDate, 4, '-', &sTime.tm_year) || !ShellDigits(&szDate, 2, '-', &sTime.tm_mon) || !ShellDigits(&szDate, 2, 0, &sTime.tm_mday) || (*szDate != '\0') ||
		!ShellDigits(&szTime, 2, ':', &sTime.tm_hour) || !ShellDigits(&szTime, 2, ':', &sTime.tm_min) || !ShellDigits(&szTime, 2, 0, &sTime.tm_sec) || (*szTime != '\0') ||
		(sTime.tm_mon < 1) || (sTime.tm_mon > 12) || (sTime.tm_mday < 1) || (sTime.tm_mday > 31) || (sTime.tm_hour > 23) || (sTime.tm_min > 59) || (sTime.tm_sec > 59))
	{
		ShellWrite("Use: date [YYYY-MM-DD hh:mm:ss] or date -zone [minutes]\n");
		return false;
	}
	sTime.tm_year -= 1900;
	sTime.tm_mon--;
	iDay = sTime.tm_mday;
	tTime = mktime(&sTime);
	if (sTime.tm_mday != iDay)
	{
		ShellWrite("date: the month hasn't that day.\n");
		return false;
	}
	uiResult = KernalSetTime(tTime);
	if (uiResult == KERNAL_RESULT_NO_CLOCK)
	{
		ShellWrite("date: the machine has no clock.\n");
		return false;
	}
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		ShellWrite("date: the clock keeps 2000 to 2199.\n");
		return false;
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// date: the local date and time, and the zone.  date 2026-12-11 14:35:02
// sets the clock first (ShellDateSet); date -zone (ShellDateZone).
//
//////////////////////////////////////////////////////////////////////////
static bool ShellDate(uint16 uiWords, char** aszWords)
{
	time_t		tTime;
	struct tm*	psTime;
	int16		iMinutes;

	if ((uiWords > 1) && (StringCompare(aszWords[1], "-zone") == 0))
	{
		ShellDateZone(uiWords, aszWords);
		return true;
	}
	if ((uiWords > 1) && !ShellDateSet(uiWords, aszWords))
	{
		return true;
	}

	if (KernalGetTime(&tTime) != KERNAL_RESULT_SUCCESS)
	{
		ShellWrite("The clock is not set.\n");
		return true;
	}
	psTime = localtime(&tTime);
	KernalGetZone(&iMinutes);
	ShellWrite(gaszShellDays[psTime->tm_wday]);
	ShellWriteChar(' ');
	ShellWriteNumber((uint32)psTime->tm_mday, 1);
	ShellWriteChar(' ');
	ShellWrite(gaszShellMonths[psTime->tm_mon]);
	ShellWriteChar(' ');
	ShellWriteNumber((uint32)(psTime->tm_year + 1900), 1);
	ShellWriteChar(' ');
	ShellWriteTwo((uint16)psTime->tm_hour);
	ShellWriteChar(':');
	ShellWriteTwo((uint16)psTime->tm_min);
	ShellWriteChar(':');
	ShellWriteTwo((uint16)psTime->tm_sec);
	ShellWriteChar(' ');
	ShellWriteZone(iMinutes);
	ShellWriteChar('\n');
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Gives the kernal the zone kept in SHELL_ZONE_PATH, if there is one.
//
//////////////////////////////////////////////////////////////////////////
static void ShellLoadZone(void)
{
	char	szZone[8];
	uint32	uiSize;
	int16	iMinutes;

	uiSize = KernalFileSize(SHELL_ZONE_PATH);
	if ((uiSize == KERNAL_FILE_NOT_FOUND) || (uiSize >= sizeof(szZone)))
	{
		return;
	}
	if (KernalFileRead(SHELL_ZONE_PATH, 0, szZone, uiSize) != KERNAL_RESULT_SUCCESS)
	{
		return;
	}
	szZone[uiSize] = '\0';
	if (ShellZoneOf(szZone, &iMinutes))
	{
		KernalSetZone(iMinutes);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// How a program ended: its exit code if it isn't 0, or why it couldn't
// run.
//
//////////////////////////////////////////////////////////////////////////
static void ShellWriteEnded(const char* szPath, uint16 uiResult, uint16 uiExitCode)
{
	if (uiResult == KERNAL_RESULT_IN_USE)
	{
		ShellWriteFileFailed(szPath, uiResult, "");
	}
	else if (uiResult != KERNAL_RESULT_EXITED)
	{
		ShellWritePath(szPath);
		ShellWrite(" couldn't be run (");
		ShellWriteNumber(uiResult, 0);
		ShellWrite(").\n");
	}
	else if (uiExitCode == KERNAL_ENDED_EXIT_CODE)
	{
		ShellWrite("Ended\n");
	}
	else if (uiExitCode != 0)
	{
		ShellWrite("Exit code ");
		ShellWriteNumber(uiExitCode, 0);
		ShellWriteChar('\n');
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The program uiProgram, started with & from szPath, kept for jobs; false
// if the list is full.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellAddJob(uint16 uiProgram, const char* szPath)
{
	uint16	i;

	for (i = 0; i < SHELL_MAX_JOBS; i++)
	{
		if (gasShellJobs[i].uiProgram == 0)
		{
			gasShellJobs[i].uiProgram = uiProgram;
			//noinspection UnboundedFormat: both are SHELL_PATH_LENGTH.
			strcpy(gasShellJobs[i].szPath, szPath);
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The job uiProgram is forgotten.
//
//////////////////////////////////////////////////////////////////////////
static void ShellForgetJob(uint16 uiProgram)
{
	uint16	i;

	for (i = 0; i < SHELL_MAX_JOBS; i++)
	{
		if (gasShellJobs[i].uiProgram == uiProgram)
		{
			gasShellJobs[i].uiProgram = 0;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The programs the shell started with &, on any processor, running or
// ended; an ended one's exit code is shown once, and then it is
// forgotten.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellJobs(uint16 uiWords, char** aszWords)
{
	SShellJob*	psJob;
	uint16		uiResult;
	uint16		uiExitCode;
	uint16		i;

	for (i = 0; i < SHELL_MAX_JOBS; i++)
	{
		psJob = &gasShellJobs[i];
		if (psJob->uiProgram == 0)
		{
			continue;
		}
		ShellWriteChar('[');
		ShellWriteNumber(psJob->uiProgram, 0);
		ShellWrite("] ");
		ShellWritePath(psJob->szPath);
		uiExitCode = 0;
		uiResult = KernalWaitForProgram(psJob->uiProgram, 0, &uiExitCode);
		if (uiResult == KERNAL_RESULT_RUNNING)
		{
			ShellWrite(" running\n");
			continue;
		}
		if (uiResult == KERNAL_RESULT_EXITED)
		{
			ShellWrite(" done, exit code ");
			ShellWriteNumber(uiExitCode, 0);
			ShellWriteChar('\n');
		}
		else
		{
			ShellWrite(" done\n");
		}
		psJob->uiProgram = 0;
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Brings a job to the foreground: it gets the console, and the shell
// waits for it to end.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellFg(uint16 uiWords, char** aszWords)
{
	uint16	uiProgram;
	uint16	uiResult;
	uint16	uiExitCode;

	if (!ShellNeeds(uiWords, 1, "fg <job>"))
	{
		return true;
	}
	uiProgram = ShellNumber(aszWords[1]);
	ShellFlush();
	uiResult = KernalGiveConsole(uiProgram);
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		ShellWrite("No job ");
		ShellWrite(aszWords[1]);
		ShellWriteChar('\n');
		return true;
	}
	uiExitCode = 0;
	uiResult = KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode);
	ShellForgetJob(uiProgram);
	if (uiResult == KERNAL_RESULT_NOT_CHILD)
	{
		ShellWrite("It isn't the shell's job.\n");
		return true;
	}
	ShellWriteEnded(aszWords[1], uiResult, uiExitCode);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Ends a running program.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellKill(uint16 uiWords, char** aszWords)
{
	if (!ShellNeeds(uiWords, 1, "kill <job>"))
	{
		return true;
	}
	if (KernalEndProgram(ShellNumber(aszWords[1])) != KERNAL_RESULT_SUCCESS)
	{
		ShellWrite("No job ");
		ShellWrite(aszWords[1]);
		ShellWriteChar('\n');
	}
	return true;
}


static bool ShellExit(uint16 uiWords, char** aszWords)
{
	return false;
}


static const SShellCommand	gasShellCommands[] =
{
	{ "help",		ShellHelp,		"What the commands are" },
	{ "ls",			ShellLs,		"ls [-l] [path]: a directory's files, with -l their dates" },
	{ "cd",			ShellCd,		"cd [path]: change the current directory (to the root without a path)" },
	{ "pwd",		ShellPwd,		"The current directory" },
	{ "cat",		ShellCat,		"cat <file>: show a file" },
	{ "cp",			ShellCp,		"cp <from> <to>: copy a file" },
	{ "rm",			ShellRm,		"rm <file>: delete a file" },
	{ "mkdir",		ShellMkdir,		"mkdir <directory>: make a directory" },
	{ "umount",		ShellUmount,	"umount <card>: let a card (/sdn, or /sdb.n on board b) go, to take it out" },
	{ "mkfs",		ShellMkfs,		"mkfs [-y] <card> [label]: format a card (/sdn or /sdb.n); -y: without asking" },
	{ "df",			ShellDf,		"df [path]: each card's size and free space, or that of the card path is on" },
	{ "lsdev",		ShellLsdev,		"The boards in the device sockets" },
	{ "lsmod",		ShellLsmod,		"The drivers loaded" },
	{ "free",		ShellFree,		"Main memory and the kernal's heap" },
	{ "mode",		ShellMode,		"mode [0|1|2]: the console's size, or its video mode" },
	{ "clear",		ShellClear,		"Clear the screen" },
	{ "uname",		ShellUname,		"The shell's version" },
	{ "date",		ShellDate,		"date [YYYY-MM-DD hh:mm:ss]: the date and time, or set them (local time); date -zone [minutes ahead of UTC]" },
	{ "jobs",		ShellJobs,		"The programs started with &, and how those that ended did" },
	{ "fg",			ShellFg,		"fg <job>: give a job the console and wait for it" },
	{ "kill",		ShellKill,		"kill <job>: end a program" },
	{ "exit",		ShellExit,		"End the shell" },
	{ NULL,			NULL,			NULL }
};


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static bool ShellHelp(uint16 uiWords, char** aszWords)
{
	const SShellCommand*	psCommand;

	for (psCommand = gasShellCommands; psCommand->szName; psCommand++)
	{
		ShellWritePadded(psCommand->szName, 9);
		ShellWrite(psCommand->szHelp);
		ShellWriteChar('\n');
	}
	ShellWrite("Anything else is a program to run, with a number for its argument; & after it runs it in the\n");
	ShellWrite("background, as a job.\n");
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// szName's program in szPath: as given, then in \OS, with ".EXE" if it has
// no extension.  False if it isn't there.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellFindProgram(const char* szName, char* szPath)
{
	char	szWithExtension[SHELL_PATH_LENGTH];
	char	szInOS[SHELL_PATH_LENGTH];

	if (strlen(szName) + 5 >= SHELL_PATH_LENGTH)
	{
		return false;
	}
	//noinspection UnboundedFormat: its length, with .EXE's, is tested just above.
	strcpy(szWithExtension, szName);
	if (!strchr(szName, '.'))
	{
		strcat(szWithExtension, ".EXE");
	}
	if (ShellMakePath(szWithExtension, szPath) && (KernalFileSize(szPath) != KERNAL_FILE_NOT_FOUND))
	{
		return true;
	}
	if (strchr(szName, '\\') || strchr(szName, '/') || (strlen(SHELL_PROGRAM_DIRECTORY) + strlen(szWithExtension) >= SHELL_PATH_LENGTH))
	{
		return false;
	}
	strcpy(szInOS, SHELL_PROGRAM_DIRECTORY);
	//noinspection UnboundedFormat: the two lengths are tested just above.
	strcat(szInOS, szWithExtension);
	return ShellMakePath(szInOS, szPath) && (KernalFileSize(szPath) != KERNAL_FILE_NOT_FOUND);
}


//////////////////////////////////////////////////////////////////////////
//
// Runs the program aszWords[0] names, with szArguments, the rest of the
// line after its name as it was typed, and waits for it to exit; with "&"
// last, starts it in the background as a job and goes on.
//
//////////////////////////////////////////////////////////////////////////
static void ShellRun(char** aszWords, char* szArguments)
{
	char	szPath[SHELL_PATH_LENGTH];
	uint16	uiLength;
	uint16	uiExitCode;
	uint16	uiResult;
	uint16	uiProgram;
	bool	bBackground;

	//The arguments without the spaces after them, and without "&" last.
	uiLength = (uint16)strlen(szArguments);
	while ((uiLength > 0) && ((szArguments[uiLength - 1] == ' ') || (szArguments[uiLength - 1] == '\t')))
	{
		uiLength--;
	}
	bBackground = (uiLength > 0) && (szArguments[uiLength - 1] == '&') && ((uiLength == 1) || (szArguments[uiLength - 2] == ' ') || (szArguments[uiLength - 2] == '\t'));
	if (bBackground)
	{
		uiLength--;
		while ((uiLength > 0) && ((szArguments[uiLength - 1] == ' ') || (szArguments[uiLength - 1] == '\t')))
		{
			uiLength--;
		}
	}
	szArguments[uiLength] = '\0';

	if (!ShellFindProgram(aszWords[0], szPath))
	{
		ShellWrite(aszWords[0]);
		ShellWrite(" isn't a command or a program.\n");
		return;
	}
	uiExitCode = 0;
	ShellFlush();
	if (bBackground)
	{
		uiResult = KernalStartProgram(szPath, szArguments, 0, &uiProgram);
		if (uiResult != KERNAL_RESULT_SUCCESS)
		{
			ShellWriteEnded(szPath, uiResult, 0);
			return;
		}
		ShellWriteChar('[');
		ShellWriteNumber(uiProgram, 0);
		ShellWrite(ShellAddJob(uiProgram, szPath) ? "]\n" : "], not listed by jobs: it lists 8 at once\n");
		return;
	}
	uiResult = KernalExecute(szPath, szArguments, &uiExitCode);
	ShellWriteEnded(szPath, uiResult, uiExitCode);
}


//////////////////////////////////////////////////////////////////////////
//
// Does what szLine says.  False if it says to end the shell.
//
//////////////////////////////////////////////////////////////////////////
static bool ShellDo(char* szLine)
{
	char*					aszWords[SHELL_MAX_WORDS];
	uint16					uiWords;
	const SShellCommand*	psCommand;
	char					szWhole[SHELL_LINE_LENGTH];
	char*					szArguments;

	//noinspection UnboundedFormat: both are SHELL_LINE_LENGTH.
	strcpy(szWhole, szLine);
	uiWords = ShellSplit(szLine, aszWords);
	if (uiWords == 0)
	{
		return true;
	}
	for (psCommand = gasShellCommands; psCommand->szName; psCommand++)
	{
		if (StringCompare(aszWords[0], psCommand->szName) == 0)
		{
			return psCommand->fCommand(uiWords, aszWords);
		}
	}
	//A program's arguments are the line after its name, as typed, quotes and all.
	szArguments = &szWhole[(aszWords[0] - szLine) + strlen(aszWords[0])];
	while ((*szArguments == ' ') || (*szArguments == '\t'))
	{
		szArguments++;
	}
	ShellRun(aszWords, szArguments);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Prompts with the current directory, reads a line and does it, until
// "exit".
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	char	szLine[SHELL_LINE_LENGTH];

	strcpy(gszShellDirectory, "\\");
	ShellLoadZone();
	ShellWrite(SHELL_VERSION ".  Type help for the commands.\n");
	for (;;)
	{
		ShellWritePath(gszShellDirectory);
		ShellWrite(" $ ");
		ShellReadLine(szLine);
		if (!ShellDo(szLine))
		{
			ShellFlush();
			return 0;
		}
	}
}

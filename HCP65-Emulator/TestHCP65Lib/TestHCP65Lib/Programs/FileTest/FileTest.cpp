//filetest.exe, TestHCP65KernalFiles's program: the kernal's file calls (COP 16) over the SD card's FAT, through
//Libc65's host.h as BaseLib uses them and through HCP65/User's KernalFile* (HCP65-IDE's TestBaseLibOnHCP65Plan.txt T4).
//It is run as \FILETEST\FILETEST.EXE, so its current directory is /FILETEST.  It checks itself and exits with the
//line of the first check that failed, 0 if none did; it leaves Output/Kept.txt, Output/Count.bin and TestNames' copy
//for the test to read off the card.  TestStdio is TestLibc65's TestLibc65StdioLargeReadWrite (TestLibc65Stdio.cpp), which runs on the
//bare simulator with the host file device: here its files are the card's.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <host.h>
#include "HCP65User.h"


#define FILE_TEST_SIZE		5000		//More than a 4KB cluster.
#define FILE_TEST_HANDLES	64			//KERNAL_MAX_OPEN_FILES.
#define FILE_TEST_SHARED	"\\FILETEST\\Output\\Shared.txt"		//TestSharing's files.
#define FILE_TEST_OTHER		"\\FILETEST\\Output\\Other.txt"
#define FILE_TEST_RENAMED	"\\FILETEST\\Output\\Renamed.txt"
#define FILE_TEST_NAME		"Fran\xE7" "ais.txt"		//TestNames' file, which the test puts on the card: its c has a cedilla.
#define CHECK(b)			do { if (!(b)) { printf("filetest.exe: check on line %d failed\n", __LINE__); return __LINE__; } } while (0)


static uint8_t	gauiBuffer[FILE_TEST_SIZE];


static uint8_t Pattern(uint32_t ui)
{
	return (uint8_t)((ui * 7) + (ui >> 8));
}


//Libc65's host.h: what BaseLib's files are on the HCP65.
static int TestHost(void)
{
	char		szDirectory[64];
	char		szName[64];
	int			iHandle;
	int			aiHandles[FILE_TEST_HANDLES];
	uint32_t	ui;
	int			i;
	int			iFound;
	bool		bFile;
	bool		bDirectory;

	CHECK(HostCurrentDirectory(szDirectory, sizeof(szDirectory)) == 9);
	CHECK(strcmp(szDirectory, "/FILETEST") == 0);
	CHECK(HostCurrentDirectory(szDirectory, 9) == 0);
	CHECK(HostIsDirectory("/FILETEST") == 1);
	CHECK(HostIsDirectory("/") == 1);
	CHECK(HostExists("FILETEST.EXE") == 1);

	//Made relative to the current directory, more than a cluster.
	CHECK(HostMakeDir("Output") == 1);
	CHECK(HostIsDirectory("Output") == 1);
	for (ui = 0; ui < FILE_TEST_SIZE; ui++)
	{
		gauiBuffer[ui] = Pattern(ui);
	}
	iHandle = HostOpen("Output/a.txt", HOST_WRITE | HOST_CREATE | HOST_TRUNCATE);
	CHECK(iHandle != 0);
	CHECK(HostWrite(iHandle, gauiBuffer, 3000) == 3000);
	CHECK(HostWrite(iHandle, &gauiBuffer[3000], FILE_TEST_SIZE - 3000) == FILE_TEST_SIZE - 3000);
	CHECK(HostTell(iHandle) == FILE_TEST_SIZE);
	CHECK(HostFlush(iHandle) == 1);
	CHECK(HostClose(iHandle) == 1);
	CHECK(HostClose(iHandle) == 0);
	CHECK(HostFileSize("Output/a.txt") == FILE_TEST_SIZE);
	CHECK(HostFileSize("/FILETEST/Output/a.txt") == FILE_TEST_SIZE);
	CHECK(HostFileSize("Output/../Output/./a.txt") == FILE_TEST_SIZE);
	CHECK(HostFileSize("Output") == -1);
	CHECK(HostFileSize("Output/none.txt") == -1);
	CHECK(HostIsDirectory("Output/a.txt") == 0);
	CHECK(HostOpen("Output/none.txt", HOST_READ) == 0);

	//Read across the cluster's end, and seek.
	memset(gauiBuffer, 0, sizeof(gauiBuffer));
	iHandle = HostOpen("Output/a.txt", HOST_READ);
	CHECK(iHandle != 0);
	CHECK(HostSize(iHandle) == FILE_TEST_SIZE);
	CHECK(HostSeek(iHandle, 4090, HOST_SEEK_SET) == 1);
	CHECK(HostRead(iHandle, gauiBuffer, 20) == 20);
	for (ui = 0; ui < 20; ui++)
	{
		CHECK(gauiBuffer[ui] == Pattern(4090 + ui));
	}
	CHECK(HostTell(iHandle) == 4110);
	CHECK(HostSeek(iHandle, -10, HOST_SEEK_CUR) == 1);
	CHECK(HostTell(iHandle) == 4100);
	CHECK(HostSeek(iHandle, -1, HOST_SEEK_END) == 1);
	CHECK(HostRead(iHandle, gauiBuffer, 20) == 1);
	CHECK(gauiBuffer[0] == Pattern(FILE_TEST_SIZE - 1));
	CHECK(HostRead(iHandle, gauiBuffer, 20) == 0);
	CHECK(HostSeek(iHandle, 0, HOST_SEEK_SET) == 1);
	CHECK(HostRead(iHandle, gauiBuffer, FILE_TEST_SIZE) == FILE_TEST_SIZE);
	for (ui = 0; ui < FILE_TEST_SIZE; ui++)
	{
		CHECK(gauiBuffer[ui] == Pattern(ui));
	}
	CHECK(HostWrite(iHandle, gauiBuffer, 1) == 0);
	CHECK(HostClose(iHandle) == 1);

	//Appended, cut and lengthened.
	iHandle = HostOpen("Output/a.txt", HOST_WRITE | HOST_APPEND);
	CHECK(iHandle != 0);
	CHECK(HostWrite(iHandle, "end", 3) == 3);
	CHECK(HostSize(iHandle) == FILE_TEST_SIZE + 3);
	CHECK(HostClose(iHandle) == 1);
	iHandle = HostOpen("Output/a.txt", HOST_READ | HOST_WRITE);
	CHECK(iHandle != 0);
	CHECK(HostSeek(iHandle, FILE_TEST_SIZE, HOST_SEEK_SET) == 1);
	CHECK(HostRead(iHandle, szName, 3) == 3);
	CHECK(memcmp(szName, "end", 3) == 0);
	CHECK(HostTruncate(iHandle, 3000) == 1);
	CHECK(HostSize(iHandle) == 3000);
	CHECK(HostTruncate(iHandle, 3500) == 1);
	CHECK(HostSize(iHandle) == 3500);
	CHECK(HostSeek(iHandle, 2999, HOST_SEEK_SET) == 1);
	CHECK(HostRead(iHandle, gauiBuffer, 600) == 501);
	CHECK(gauiBuffer[0] == Pattern(2999));
	for (ui = 1; ui < 501; ui++)
	{
		CHECK(gauiBuffer[ui] == 0);
	}

	//Past the end: kept until a write fills the gap with zeros, as C's files do.  Not before the start.
	CHECK(HostSeek(iHandle, 4000, HOST_SEEK_SET) == 1);
	CHECK(HostTell(iHandle) == 4000);
	CHECK(HostSize(iHandle) == 3500);
	CHECK(HostRead(iHandle, gauiBuffer, 1) == 0);
	CHECK(HostSeek(iHandle, 10, HOST_SEEK_CUR) == 1);
	CHECK(HostTell(iHandle) == 4010);
	CHECK(HostSeek(iHandle, -5000, HOST_SEEK_CUR) == 0);

	//Past 4GB, which the kernal's 32 bit positions can't hold: refused, and the position is left where it was.  An
	//offset from where the file is that is too long for the kernal's signed 32 bits still gets there.
	CHECK(HostSeek(iHandle, 0x140000000LL, HOST_SEEK_SET) == 0);
	CHECK(HostSeek(iHandle, 0x100000000LL, HOST_SEEK_CUR) == 0);
	CHECK(HostSeek(iHandle, 0xFFFFF800LL, HOST_SEEK_CUR) == 0);
	CHECK(HostSeek(iHandle, 0xFFFFF800LL, HOST_SEEK_END) == 0);
	CHECK(HostSeek(iHandle, -0x100000000LL, HOST_SEEK_END) == 0);
	CHECK(HostSeek(iHandle, -1, HOST_SEEK_SET) == 0);
	CHECK(HostTell(iHandle) == 4010);
	CHECK(HostSeek(iHandle, 0xC0000000LL, HOST_SEEK_CUR) == 1);
	CHECK(HostTell(iHandle) == 0xC0000FAALL);
	CHECK(HostSeek(iHandle, 0x7FFFFFFFLL, HOST_SEEK_CUR) == 0);
	CHECK(HostTell(iHandle) == 0xC0000FAALL);
	CHECK(HostSeek(iHandle, 0x3FFFF055LL, HOST_SEEK_CUR) == 1);
	CHECK(HostTell(iHandle) == 0xFFFFFFFFLL);
	CHECK(HostSeek(iHandle, 1, HOST_SEEK_CUR) == 0);
	CHECK(HostSeek(iHandle, -0xFFFFF055LL, HOST_SEEK_CUR) == 1);
	CHECK(HostTell(iHandle) == 4010);
	CHECK(HostTruncate(iHandle, 0x100000000LL) == 0);
	CHECK(HostTruncate(iHandle, -1) == 0);
	CHECK(HostSize(iHandle) == 3500);
	CHECK(HostTell(iHandle) == 4010);

	CHECK(HostWrite(iHandle, "x", 1) == 1);
	CHECK(HostSize(iHandle) == 4011);
	CHECK(HostTell(iHandle) == 4011);
	CHECK(HostSeek(iHandle, 3500, HOST_SEEK_SET) == 1);
	CHECK(HostRead(iHandle, gauiBuffer, 600) == 511);
	for (ui = 0; ui < 510; ui++)
	{
		CHECK(gauiBuffer[ui] == 0);
	}
	CHECK(gauiBuffer[510] == 'x');
	CHECK(HostTruncate(iHandle, 3500) == 1);
	CHECK(HostClose(iHandle) == 1);

	//Renamed, touched, listed.
	CHECK(HostRename("Output/a.txt", "Output/b.txt") == 1);
	CHECK(HostExists("Output/a.txt") == 0);
	CHECK(HostFileSize("Output/b.txt") == 3500);
	CHECK(HostMakeDir("Output/Sub") == 1);
	CHECK(HostMakeDir("Output/Sub/Deeper") == 1);
	CHECK(HostTouch("Output/Sub/c.txt") == 1);
	CHECK(HostFileSize("Output/Sub/c.txt") == 0);
	CHECK(HostTouch("Output/Sub/Deeper/d.txt") == 1);
	bFile = false;
	bDirectory = false;
	for (i = 0; ; i++)
	{
		iFound = HostFindFile("Output", (uint32_t)i, szName, sizeof(szName));
		if (iFound == HOST_FIND_NONE)
		{
			break;
		}
		if ((iFound == HOST_FIND_FILE) && (strcmp(szName, "b.txt") == 0))
		{
			bFile = true;
		}
		else if ((iFound == HOST_FIND_DIRECTORY) && (strcmp(szName, "Sub") == 0))
		{
			bDirectory = true;
		}
		else
		{
			CHECK(false);
		}
	}
	CHECK((i == 2) && bFile && bDirectory);

	//Every handle the kernal has, then one too many.
	for (i = 0; i < FILE_TEST_HANDLES; i++)
	{
		aiHandles[i] = HostOpen("Output/b.txt", HOST_READ);
		CHECK(aiHandles[i] != 0);
	}
	CHECK(HostOpen("Output/b.txt", HOST_READ) == 0);
	for (i = 0; i < FILE_TEST_HANDLES; i++)
	{
		CHECK(HostClose(aiHandles[i]) == 1);
	}
	CHECK(HostRead(99, gauiBuffer, 1) == 0);
	CHECK(HostTell(99) == -1);

	//Removed with what it holds, but not the program's own folder or the root.
	CHECK(HostRemoveDir("/") == 0);
	CHECK(HostRemoveDir(".") == 0);
	CHECK(HostRemoveDir("/FILETEST") == 0);
	CHECK(HostRemoveDir("Output/Sub") == 1);
	CHECK(HostExists("Output/Sub") == 0);
	CHECK(HostRemoveDir("Output/Sub") == 1);		//Already removed, as CFileUtil::RemoveDir has it.
	CHECK(HostRemoveDir("Output/b.txt") == 0);
	CHECK(HostMakeDir("Output/Sub") == 1);
	CHECK(HostDelete("Output/Sub") == 0);
	CHECK(HostRemoveDir("Output/Sub") == 1);
	CHECK(HostDelete("Output/b.txt") == 1);
	CHECK(HostDelete("Output/b.txt") == 1);		//Already deleted, as CFileUtil::Delete has it.
	CHECK(HostFindFile("Output", 0, szName, sizeof(szName)) == HOST_FIND_NONE);

	iHandle = HostOpen("Output/Kept.txt", HOST_WRITE | HOST_CREATE);
	CHECK(iHandle != 0);
	CHECK(HostWrite(iHandle, "Kept\n", 5) == 5);
	CHECK(HostClose(iHandle) == 1);
	return 0;
}


//C's files over host.h: more than 64KB at a time, in and out of malloc32 blocks.
static int TestStdio(void)
{
	unsigned char*	pucWrite;
	unsigned char*	pucRead;
	unsigned long	i;
	FILE*			f;

	pucWrite = (unsigned char*)malloc32(100000UL);
	pucRead = (unsigned char*)malloc32(100000UL);
	CHECK((pucWrite != NULL) && (pucRead != NULL));
	for (i = 0; i < 100000UL; i++)
	{
		pucWrite[i] = (unsigned char)(i * 7 + (i >> 8));
		pucRead[i] = 0;
	}
	f = fopen("Output/Product.bin", "wb");
	CHECK(f != NULL);
	CHECK(fwrite(pucWrite, 500, 200, f) == 200);
	CHECK(ftell(f) == 100000L);
	CHECK(fclose(f) == 0);
	f = fopen("Output/Product.bin", "rb");
	CHECK(f != NULL);
	CHECK(fread(pucRead, 500, 200, f) == 200);
	CHECK(fread(pucRead, 1, 1, f) == 0);
	CHECK(feof(f) != 0);
	CHECK(fclose(f) == 0);
	CHECK(memcmp32(pucWrite, pucRead, 100000UL) == 0);
	for (i = 0; i < 100000UL; i++)
	{
		pucRead[i] = 0;
	}
	f = fopen("Output/Count.bin", "wb");
	CHECK(f != NULL);
	CHECK(fwrite32(pucWrite, 1, 100000UL, f) == 100000UL);
	CHECK(fwrite32(pucWrite, 70000UL, 1, f) == 1);
	CHECK(ftell(f) == 170000L);
	CHECK(fclose(f) == 0);
	f = fopen("Output/Count.bin", "rb");
	CHECK(f != NULL);
	CHECK(fread32(pucRead, 1, 100000UL, f) == 100000UL);
	CHECK(memcmp32(pucWrite, pucRead, 100000UL) == 0);
	for (i = 0; i < 100000UL; i++)
	{
		pucRead[i] = 0;
	}
	CHECK(fread32(pucRead, 70000UL, 1, f) == 1);
	CHECK(memcmp32(pucWrite, pucRead, 70000UL) == 0);
	CHECK(fread32(pucRead, 70000UL, 1, f) == 0);
	CHECK(fclose(f) == 0);
	CHECK(remove("Output/Product.bin") == 0);
	CHECK(fopen("Output/Product.bin", "rb") == NULL);

	//A byte at a time (buffered under the kernal), read back through the same FILE, and a seek past what is buffered.
	f = fopen("Output/Bytes.bin", "w+b");
	CHECK(f != NULL);
	for (i = 0; i < 3000UL; i++)
	{
		CHECK(fputc((int)pucWrite[i], f) == (int)pucWrite[i]);
	}
	CHECK(ftell(f) == 3000L);
	CHECK(fseek(f, 1000L, SEEK_SET) == 0);
	CHECK(fread(pucRead, 1, 10, f) == 10);
	CHECK(memcmp(pucWrite + 1000, pucRead, 10) == 0);
	CHECK(fseek(f, 0L, SEEK_END) == 0);
	CHECK(fputc('x', f) == 'x');
	CHECK(fseek(f, -1L, SEEK_END) == 0);
	CHECK(fgetc(f) == 'x');
	CHECK(fclose(f) == 0);
	f = fopen("Output/Bytes.bin", "rb");
	CHECK(f != NULL);
	CHECK(fread(pucRead, 1, 4000, f) == 3001);
	CHECK(memcmp(pucWrite, pucRead, 3000) == 0);
	CHECK(fclose(f) == 0);
	CHECK(remove("Output/Bytes.bin") == 0);

	//Left open: written when the program ends.
	f = fopen("Output/Unclosed.txt", "w");
	CHECK(f != NULL);
	CHECK(fprintf(f, "Written at the end\n") == 19);
	free(pucRead);
	free(pucWrite);
	return 0;
}


//setvbuf's buffers (TestBaseLibOnHCP65Plan.txt question 12): the caller's, of 64 bytes, holds what wasn't written
//yet; line buffered, a newline writes it; unbuffered and 4KB files read back whole.  It is refused once a file is
//written to, for the console and for an unknown mode.
static int TestBuffers(void)
{
	char	acBuffer[64];
	char	acRead[200];
	int		i;
	FILE*	f;

	for (i = 0; i < 200; i++)
	{
		acRead[i] = 0;
	}
	CHECK(setvbuf(stdout, NULL, _IONBF, 0) != 0);

	f = fopen("Output/Sized.bin", "wb");
	CHECK(f != NULL);
	CHECK(setvbuf(f, NULL, 7, 0) != 0);
	CHECK(setvbuf(f, acBuffer, _IOFBF, sizeof(acBuffer)) == 0);
	for (i = 0; i < 100; i++)
	{
		CHECK(fputc((int)Pattern((uint32_t)i), f) == (int)Pattern((uint32_t)i));
	}
	for (i = 64; i < 100; i++)
	{
		CHECK(acBuffer[i - 64] == (char)Pattern((uint32_t)i));
	}
	CHECK(setvbuf(f, NULL, _IONBF, 0) != 0);
	CHECK(fclose(f) == 0);
	f = fopen("Output/Sized.bin", "rb");
	CHECK(f != NULL);
	CHECK(fread(acRead, 1, 200, f) == 100);
	CHECK(fclose(f) == 0);
	for (i = 0; i < 100; i++)
	{
		CHECK(acRead[i] == (char)Pattern((uint32_t)i));
	}

	f = fopen("Output/Lines.txt", "w");
	CHECK(f != NULL);
	CHECK(setvbuf(f, acBuffer, _IOLBF, sizeof(acBuffer)) == 0);
	CHECK(fputs("one\n", f) >= 0);
	CHECK(fputs("tw", f) >= 0);
	CHECK((acBuffer[0] == 't') && (acBuffer[1] == 'w') && (acBuffer[2] == 'e'));
	CHECK(fclose(f) == 0);
	f = fopen("Output/Lines.txt", "r");
	CHECK(f != NULL);
	CHECK(fread(acRead, 1, 200, f) == 6);
	CHECK(fclose(f) == 0);
	CHECK(memcmp(acRead, "one\ntw", 6) == 0);

	f = fopen("Output/Unbuffered.bin", "wb");
	CHECK(f != NULL);
	CHECK(setvbuf(f, NULL, _IONBF, 0) == 0);
	for (i = 0; i < 150; i++)
	{
		CHECK(fputc((int)Pattern((uint32_t)i), f) == (int)Pattern((uint32_t)i));
	}
	CHECK(fclose(f) == 0);

	f = fopen("Output/Big.bin", "wb");
	CHECK(f != NULL);
	CHECK(setvbuf(f, NULL, _IOFBF, 4096) == 0);
	CHECK(fwrite(gauiBuffer, 1, FILE_TEST_SIZE, f) == FILE_TEST_SIZE);
	for (i = 0; i < 150; i++)
	{
		CHECK(fputc((int)Pattern((uint32_t)i), f) == (int)Pattern((uint32_t)i));
	}
	CHECK(fclose(f) == 0);

	f = fopen("Output/Unbuffered.bin", "rb");
	CHECK(f != NULL);
	CHECK(fread(acRead, 1, 200, f) == 150);
	CHECK(fclose(f) == 0);
	for (i = 0; i < 150; i++)
	{
		CHECK(acRead[i] == (char)Pattern((uint32_t)i));
	}
	f = fopen("Output/Big.bin", "rb");
	CHECK(f != NULL);
	CHECK(fseek(f, FILE_TEST_SIZE, SEEK_SET) == 0);
	CHECK(fread(acRead, 1, 200, f) == 150);
	CHECK(fclose(f) == 0);
	for (i = 0; i < 150; i++)
	{
		CHECK(acRead[i] == (char)Pattern((uint32_t)i));
	}

	CHECK(remove("Output/Sized.bin") == 0);
	CHECK(remove("Output/Lines.txt") == 0);
	CHECK(remove("Output/Unbuffered.bin") == 0);
	CHECK(remove("Output/Big.bin") == 0);
	return 0;
}


//HCP65/User's calls, as the kernal has them: "\" paths from the card's root.
static int TestUser(void)
{
	char		szPath[64];
	uint16		uiHandle;
	uint16		uiFound;
	uint32		uiSize;
	uint32		uiDone;

	CHECK(KernalProgramPath(szPath, sizeof(szPath)) == KERNAL_RESULT_SUCCESS);
	CHECK(strcmp(szPath, "\\FILETEST\\FILETEST.EXE") == 0);
	CHECK(KernalProgramPath(szPath, 5) != KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileOpen("\\FILETEST\\Output\\Kept.txt", KERNAL_FILE_READ, &uiHandle) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileGetSize(uiHandle, &uiSize) == KERNAL_RESULT_SUCCESS);
	CHECK(uiSize == 5);
	CHECK(KernalFileReadHandle(uiHandle, szPath, 10, &uiDone) == KERNAL_RESULT_SUCCESS);
	CHECK((uiDone == 5) && (memcmp(szPath, "Kept\n", 5) == 0));
	CHECK(KernalFileTell(uiHandle, &uiSize) == KERNAL_RESULT_SUCCESS);
	CHECK(uiSize == 5);
	CHECK(KernalFileClose(uiHandle) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileClose(uiHandle) == KERNAL_RESULT_BAD_HANDLE);
	CHECK(KernalFileFind("\\FILETEST\\Output", &uiFound, &uiSize) == KERNAL_RESULT_SUCCESS);
	CHECK(uiFound == KERNAL_FIND_DIRECTORY);
	CHECK(KernalRemoveDirectory("\\FILETEST\\Output") == KERNAL_RESULT_NOT_EMPTY);

	//One left open: the kernal closes it when the program ends.
	CHECK(KernalFileOpen("\\FILETEST\\Output\\Kept.txt", KERNAL_FILE_READ, &uiHandle) == KERNAL_RESULT_SUCCESS);
	return 0;
}


//A file open for writing is that one handle's, and one open for reading can't be changed: any other use of it is refused
//(KERNAL_RESULT_IN_USE), by handle or by path.
static int TestSharing(void)
{
	char		szText[16];
	uint16		uiHandle;
	uint16		uiOther;
	uint16		uiResult;
	uint32		uiDone;

	//Deleted while it is open, then another file made: what is written to the first mustn't reach the second.
	CHECK(KernalFileOpen(FILE_TEST_SHARED, KERNAL_FILE_WRITE | KERNAL_FILE_CREATE | KERNAL_FILE_TRUNCATE, &uiHandle) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileWriteHandle(uiHandle, "Shared\n", 7, &uiDone) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileFlush(uiHandle) == KERNAL_RESULT_SUCCESS);
	uiResult = KernalFileDelete(FILE_TEST_SHARED);
	CHECK(KernalFileWrite(FILE_TEST_OTHER, "Other\n", 6) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileWriteHandle(uiHandle, "More\n", 5, &uiDone) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileFlush(uiHandle) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileRead(FILE_TEST_OTHER, 0, szText, 6) == KERNAL_RESULT_SUCCESS);
	CHECK(memcmp(szText, "Other\n", 6) == 0);
	CHECK(uiResult == KERNAL_RESULT_IN_USE);

	//The rest of what can be done to a file open for writing.  Its name isn't case sensitive.
	CHECK(KernalFileOpen(FILE_TEST_SHARED, KERNAL_FILE_READ, &uiOther) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileOpen("\\filetest\\OUTPUT\\shared.TXT", KERNAL_FILE_READ, &uiOther) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileOpen(FILE_TEST_SHARED, KERNAL_FILE_WRITE, &uiOther) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileOpen(FILE_TEST_SHARED, KERNAL_FILE_WRITE | KERNAL_FILE_CREATE | KERNAL_FILE_TRUNCATE, &uiOther) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileWrite(FILE_TEST_SHARED, "New\n", 4) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileTouch(FILE_TEST_SHARED) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileRename(FILE_TEST_SHARED, FILE_TEST_RENAMED) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileRead(FILE_TEST_SHARED, 0, szText, 7) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileLoad(FILE_TEST_SHARED, szText, sizeof(szText)) == KERNAL_RESULT_IN_USE);
	CHECK(KernalExecute(FILE_TEST_SHARED, "", &uiResult) == KERNAL_RESULT_IN_USE);
	CHECK(HostOpen("Output/Shared.txt", HOST_READ) == 0);
	CHECK(KernalFileSize(FILE_TEST_SHARED) == 12);

	//None of it changed the file, and closing it lets it go.
	CHECK(KernalFileClose(uiHandle) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileRead(FILE_TEST_SHARED, 0, szText, 12) == KERNAL_RESULT_SUCCESS);
	CHECK(memcmp(szText, "Shared\nMore\n", 12) == 0);

	//Any number of handles may read it, but nothing may change it until the last is closed.
	CHECK(KernalFileOpen(FILE_TEST_SHARED, KERNAL_FILE_READ, &uiHandle) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileOpen(FILE_TEST_SHARED, KERNAL_FILE_READ, &uiOther) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileRead(FILE_TEST_SHARED, 7, szText, 5) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileOpen(FILE_TEST_SHARED, KERNAL_FILE_WRITE, &uiResult) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileOpen(FILE_TEST_SHARED, KERNAL_FILE_READ | KERNAL_FILE_CREATE, &uiResult) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileClose(uiOther) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileWrite(FILE_TEST_SHARED, "New\n", 4) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileTouch(FILE_TEST_SHARED) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileDelete(FILE_TEST_SHARED) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileRename(FILE_TEST_SHARED, FILE_TEST_RENAMED) == KERNAL_RESULT_IN_USE);
	CHECK(KernalFileReadHandle(uiHandle, szText, 16, &uiDone) == KERNAL_RESULT_SUCCESS);
	CHECK((uiDone == 12) && (memcmp(szText, "Shared\nMore\n", 12) == 0));

	//Another file isn't affected.
	CHECK(KernalFileOpen(FILE_TEST_OTHER, KERNAL_FILE_WRITE, &uiOther) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileClose(uiOther) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileDelete(FILE_TEST_OTHER) == KERNAL_RESULT_SUCCESS);

	CHECK(KernalFileClose(uiHandle) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileRename(FILE_TEST_SHARED, FILE_TEST_RENAMED) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileDelete(FILE_TEST_RENAMED) == KERNAL_RESULT_SUCCESS);
	return 0;
}


//Names with accented letters, which are Latin-1: a file a PC put on the card is listed and opened, whatever the letter's
//case, and copied under such a name.
static int TestNames(void)
{
	char	szName[64];
	char	szText[12];
	int		i;
	int		iFound;

	i = 0;
	do
	{
		iFound = HostFindFile(".", (uint32_t)i, szName, sizeof(szName));
		CHECK(iFound != HOST_FIND_NONE);
		i++;
	}
	while (strcmp(szName, FILE_TEST_NAME) != 0);
	CHECK(iFound == HOST_FIND_FILE);

	CHECK(KernalFileSize("\\FILETEST\\FRAN\xC7" "AIS.TXT") == 12);
	CHECK(KernalFileRead("\\FILETEST\\" FILE_TEST_NAME, 0, szText, 12) == KERNAL_RESULT_SUCCESS);
	CHECK(memcmp(szText, "Put by a PC\n", 12) == 0);

	CHECK(HostMakeDir("Output/\xC9t\xE9") == 1);
	CHECK(KernalFileWrite("\\FILETEST\\Output\\\xE9T\xC9\\Copy.txt", szText, 12) == KERNAL_RESULT_SUCCESS);
	CHECK(HostRename("Output/\xC9t\xE9/Copy.txt", "Output/\xC9t\xE9/" FILE_TEST_NAME) == 1);
	CHECK(HostExists("Output/\xC9T\xC9/" FILE_TEST_NAME) != 0);

	//0x80 to 0x9F are Latin-1's control characters.
	CHECK(KernalFileWrite("\\FILETEST\\Output\\a\x85.txt", szText, 12) != KERNAL_RESULT_SUCCESS);
	return 0;
}


int main(void)
{
	int		iLine;

	iLine = TestHost();
	if (iLine == 0)
	{
		iLine = TestStdio();
	}
	if (iLine == 0)
	{
		iLine = TestBuffers();
	}
	if (iLine == 0)
	{
		iLine = TestSharing();
	}
	if (iLine == 0)
	{
		iLine = TestUser();
	}
	if (iLine == 0)
	{
		iLine = TestNames();
	}
	return iLine;
}

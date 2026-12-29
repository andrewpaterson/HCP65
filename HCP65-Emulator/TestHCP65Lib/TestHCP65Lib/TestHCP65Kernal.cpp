#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "BaseLib/ChunkFileHeader.h"
#include "BaseLib/ChunkFileIndex.h"
#include "BaseLib/FileUtil.h"
#include "BaseLib/FatImageFile.h"
#include "BaseLib/ArrayUint8.h"
#include "BaseLib/GlobalDataTypesIO.h"
#include "BaseLib/IntelHex.h"
#include "BaseLib/MemoryFile.h"
#include "BaseLib/PointerFunctions.h"
#include "BaseLib/ConstructorCall.h"
#include "BaseLib/DataMemory.h"
#include "BaseLib/TextFile.h"
#include "BaseLib/Timer.h"
#include "BaseLib/NativeThread.h"
#include "Assembler65Lib/Asm65Object.h"
#include "Assembler65Lib/AsmW65C816StackWalker.h"
#include "AssemblerLib/AsmProfile.h"
#include "Assembler65Lib/Asm65ProfileRecorder.h"
#include "Assembler65Lib/Asm65ProfiledCore.h"
#include "StandardLib/Objects.h"
#include "SupportLib/MODReader.h"
#include "SupportLib/ModPlayer.h"
#include "SupportLib/ImageReader.h"
#include "SupportLib/ImageCel.h"
#include "SupportLib/SFTWriter.h"
#include "HCP65Lib/HCP65.h"
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65DebugTarget.h"
#include "HCP65Lib/HCP65Audio.h"
#include "HCP65Lib/HCP65Coprocessor.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65UART.h"
#include "HCP65Lib/HCP65VIA.h"
#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65PS2Keyboard.h"
#include "HCP65Lib/HCP65Blitter.h"
#include "HCP65Lib/HCP65Graphics.h"
#include "HCP65Lib/HCP65LCD.h"
#include "HCP65Lib/HCP65Terminal.h"
#include "HCP65Lib/HCP65UARTPrinter.h"
#include "HCP65Lib/HCP65Video.h"
#include "HCP65Lib/HCP65Mainboard.h"
#include "ThreadLib/SharedMemoryChannel.h"
#include "EmulatorDebugLib/DebugServer.h"
#include "EmulatorDebugLib/DebugClient.h"
#include "TestLib/Assert.h"
#include "TestLib/TestFiles.h"
#include "HCP65KernalBuilder.h"
#include "HCP65ExeBuilder.h"
#include "HCP65DriverBuilder.h"
#include "TestHCP65Kernal.h"
#include "TestHCP65Channel.h"
#include "TestHCP65KernalProfiler.h"


#define TEST_KERNAL_OUTPUT_PATHS	256	//TestKernalOutput's names: a whole run has 75 cards (2026-12-13).
#define TEST_KERNAL_CACHE_WAIT		900	//Seconds TestKernalCacheClaim waits for another process's build.
#define TEST_KERNAL_CACHE_NAME		80	//Characters of a key in its cache file's name (TestKernalCachePath).
#include "../../../ModPlay/ModPlaySamples.h"


//What TestKernalBootLarge saw of interrupts while the kernal's copier ran: the UART bytes it sent the program once it
//was ready, and the IRQs taken from user mode, and of those from the copier.
struct STestLowInterrupts
{
	uint32	uiSent;
	uint32	uiFromUser;
	uint32	uiFromCopier;
};


//TEST_HCP65_TIME_COP (environment): the boot test times each heap call (COP from the program to back in user mode)
//that maps or unmaps banks.
#define TEST_HCP65_COP_ENTRY			0x00FF04	//Start.asm's CopStub, the native COP vector's (text.Stubs at $FF00).
#define TEST_HCP65_COP_MAX_STEPS		4000		//A call that hasn't reached either by then isn't timed.
struct STestCopTimes
{
	uint32	auiCount[2];	//Map, unmap.
	uint64	auiTotal[2];
	uint64	auiLeast[2];
	uint64	auiMost[2];
	uint32	uiCops;			//Every COP the vector's breakpoint stopped at.
};


static int64		giTestKernalBuildMicroseconds;	//Spent in the builders (TestKernalBuilt), for TEST_HCP65_TIMES.
static const char*	gszTestKernalTimed;				//The kernal test running, giTestKernalTimedStart its start.
static int64		giTestKernalTimedStart;
static int64		giTestKernalTimedBuild;			//giTestKernalBuildMicroseconds as it started.


//////////////////////////////////////////////////////////////////////////
//
// A build that started at iStart (GetDebugMicroseconds) has ended: its
// time is counted for TEST_HCP65_TIMES.
//
//////////////////////////////////////////////////////////////////////////
void TestKernalBuilt(int64 iStart)
{
	giTestKernalBuildMicroseconds += GetDebugMicroseconds() - iStart;
}


//////////////////////////////////////////////////////////////////////////
//
// The folder the kernal tests write in, Output, or Output/<label> in a
// part (TestPartLabel) run beside others: each part boots its own copies
// of the cards.  With szName, the folder's szName.  The paths are kept
// for the run, so what is returned can be held: a name's is the same
// each time.
//
//////////////////////////////////////////////////////////////////////////
const char* TestKernalOutput(const char* szName)
{
	static char		aszNames[TEST_KERNAL_OUTPUT_PATHS][64];
	static char		aszPaths[TEST_KERNAL_OUTPUT_PATHS][256];
	static size		uiPaths = 0;
	static char		szFolder[192] = "";
	const char*		szLabel;
	size			i;

	if (szFolder[0] == '\0')
	{
		szLabel = TestPartLabel();
		snprintf(szFolder, sizeof(szFolder), (szLabel[0] != '\0') ? "Output" _FS_ "%s" : "Output", szLabel);
	}
	if (!szName)
	{
		return szFolder;
	}
	for (i = 0; i < uiPaths; i++)
	{
		if (strcmp(aszNames[i], szName) == 0)
		{
			return aszPaths[i];
		}
	}
	if ((uiPaths == TEST_KERNAL_OUTPUT_PATHS) || (strlen(szName) >= sizeof(aszNames[0])))
	{
		AssertTrue(false);  //More names than TEST_KERNAL_OUTPUT_PATHS, or a longer one.
		return szFolder;
	}
	strcpy(aszNames[uiPaths], szName);
	snprintf(aszPaths[uiPaths], sizeof(aszPaths[0]), "%s" _FS_ "%s", szFolder, szName);
	uiPaths++;
	return aszPaths[uiPaths - 1];
}


//////////////////////////////////////////////////////////////////////////
//
// The build cache's folder appended to pszFolder, and whether it is shared
// with other processes, a run's other parts, which is emptied by the run
// rather than by the kernal tests: TEST_HCP65_BUILD_CACHE's;
// TEST_PARALLEL_SHARED's BuildCache (RunParallel.py's folder for a run);
// else BuildCache in the kernal tests' Output.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalCacheFolder(CChars* pszFolder)
{
	const char*	szDirectory;

	szDirectory = getenv("TEST_HCP65_BUILD_CACHE");
	if (szDirectory)
	{
		pszFolder->Append(szDirectory);
		return true;
	}
	szDirectory = getenv("TEST_PARALLEL_SHARED");
	if (szDirectory)
	{
		pszFolder->Append(szDirectory);
		pszFolder->Append(_FS_ "BuildCache");
		return true;
	}
	pszFolder->Append(TestKernalOutput("BuildCache"));
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The build cache: what a build of a program, a driver or a coprocessor
// program made, kept in a folder so the same build again (in this run, or
// in another process of a run that shares the folder) is copied rather
// than compiled.  Its files are named by the build's key (what it builds,
// its project and its options), with szExtension after it.  The folder
// (TestKernalCacheFolder) is emptied as a run starts: sources don't change
// during a run, so a key needs no more than that.  A key longer than
// TEST_KERNAL_CACHE_NAME keeps its start and a hash of the whole: with the
// folder and TestKernalCacheStore's temporary name after it, the path must
// stay under Windows' 260 characters (TESTSTD's .debug and .map didn't, so
// they were never kept, and the other StandardLib groups couldn't fetch
// them).
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalCachePath(CChars* pszPath, const char* szKey, const char* szExtension)
{
	size		i;
	size		uiLength;
	char		c;
	uint64		uiHash;

	pszPath->Init();
	TestKernalCacheFolder(pszPath);
	pszPath->Append(_FS_);
	uiLength = strlen(szKey);
	for (i = 0; (i < uiLength) && (i < TEST_KERNAL_CACHE_NAME); i++)
	{
		c = szKey[i];
		pszPath->Append((((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) || ((c >= '0') && (c <= '9'))) ? c : '_');
	}
	if (uiLength > TEST_KERNAL_CACHE_NAME)
	{
		//FNV-1a.
		uiHash = 0xCBF29CE484222325ULL;
		for (i = 0; i < uiLength; i++)
		{
			uiHash = (uiHash ^ (uint8)szKey[i]) * 0x100000001B3ULL;
		}
		pszPath->Append('_')->AppendHex(uiHash, 16);
	}
	pszPath->Append(szExtension);
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal tests' Output folder and the cache's made, the cache emptied
// unless it is a shared one (whose run empties it).
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalStartCache(void)
{
	CFileUtil	cFileUtil;
	CChars		szFolder;

	cFileUtil.TouchDir("Output");
	cFileUtil.TouchDir(TEST_HCP65_OUTPUT);
	szFolder.Init();
	if (!TestKernalCacheFolder(&szFolder))
	{
		cFileUtil.RemoveDir(szFolder.Text());
	}
	cFileUtil.TouchDir(szFolder.Text());
	szFolder.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// szFile kept in the cache for szKey, as szExtension.  Written under a
// name of its own first, then renamed: another process sharing the cache
// never reads half a file, and if it kept the same build first, its copy
// stays.  A copy that can't be made fails the check.
//
//////////////////////////////////////////////////////////////////////////
void TestKernalCacheStore(const char* szFile, const char* szKey, const char* szExtension)
{
	CFileUtil	cFileUtil;
	CChars		szPath;
	CChars		szTemporary;
	bool		bCopied;

	TestKernalCachePath(&szPath, szKey, szExtension);
	szTemporary.Init(szPath);
	szTemporary.Append(".");
	szTemporary.Append(TestPartLabel());
	szTemporary.Append((int64)GetDebugMicroseconds());
	bCopied = cFileUtil.Copy(szFile, szTemporary.Text());
	AssertTrue(bCopied);
	if (bCopied)
	{
		if (rename(szTemporary.Text(), szPath.Text()) != 0)
		{
			cFileUtil.Delete(szTemporary.Text());
		}
	}
	szTemporary.Kill();
	szPath.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Called when szKey's build (its szExtension file) is not in the cache:
// true once another process has kept it, false if this one is to build it.
// The first to want it claims it (its .lock file, made only if it isn't
// there) and the others wait for its file, so processes sharing the
// cache, started together, don't make the same build side by side.  A
// claim is left with TestKernalCacheRelease once the build is kept (or
// failed: a waiting process then claims it).  After TEST_KERNAL_CACHE_WAIT
// seconds a process builds it anyway.
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalCacheClaim(const char* szKey, const char* szExtension)
{
	CFileUtil	cFileUtil;
	CChars		szLock;
	CChars		szPath;
	FILE*		pFile;
	int			iWaited;
	bool		bKept;

	TestKernalCachePath(&szLock, szKey, ".lock");
	TestKernalCachePath(&szPath, szKey, szExtension);
	bKept = false;
	for (iWaited = 0; iWaited < TEST_KERNAL_CACHE_WAIT * 10; iWaited++)
	{
		if (cFileUtil.Exists(szPath.Text()))
		{
			bKept = true;
			break;
		}
		pFile = fopen(szLock.Text(), "wx");
		if (pFile)
		{
			fclose(pFile);
			break;
		}
		ThreadSleep(100);
	}
	szPath.Kill();
	szLock.Kill();
	return bKept;
}


//////////////////////////////////////////////////////////////////////////
//
// The claim on szKey's build (TestKernalCacheClaim) left.
//
//////////////////////////////////////////////////////////////////////////
void TestKernalCacheRelease(const char* szKey)
{
	CFileUtil	cFileUtil;
	CChars		szLock;

	TestKernalCachePath(&szLock, szKey, ".lock");
	cFileUtil.Delete(szLock.Text());
	szLock.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The cache's file for szKey and szExtension copied to szDest; false if
// it has none.
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalCacheFetch(const char* szKey, const char* szExtension, const char* szDest)
{
	CFileUtil	cFileUtil;
	CChars		szPath;
	bool		bResult;

	TestKernalCachePath(&szPath, szKey, szExtension);
	bResult = cFileUtil.Exists(szPath.Text());
	if (bResult)
	{
		cFileUtil.Delete(szDest);
		bResult = cFileUtil.Copy(szPath.Text(), szDest);
	}
	szPath.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The cache's file for szKey and szExtension read into *paiBytes; false
// if it has none.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalCacheRead(const char* szKey, const char* szExtension, CArrayUint8* paiBytes)
{
	CChars	szPath;
	FILE*	pFile;
	long	lSize;
	uint8*	puiBytes;
	bool	bResult;

	TestKernalCachePath(&szPath, szKey, szExtension);
	pFile = fopen(szPath.Text(), "rb");
	szPath.Kill();
	if (!pFile)
	{
		return false;
	}
	fseek(pFile, 0, SEEK_END);
	lSize = ftell(pFile);
	fseek(pFile, 0, SEEK_SET);
	bResult = lSize > 0;
	if (bResult)
	{
		puiBytes = paiBytes->InsertNumAt((size)lSize, paiBytes->NumElements());
		bResult = fread(puiBytes, 1, (size_t)lSize, pFile) == (size_t)lSize;
	}
	fclose(pFile);
	return bResult;
}

//////////////////////////////////////////////////////////////////////////
//
// The boards szMachine describes, plugged into pcHCP65.
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalPlugIn(CTestMainboard* pcMainboard, CHCP65* pcHCP65, const char* szMachine)
{
	CChars		szError;
	CChars		szText;
	CChars		szName;
	CTextFile	cFile;
	CFileUtil	cFileUtil;
	bool		bResult;

	//In a part (TestKernalOutput) its cards are in the part's folder: the machine is read from a copy there, naming
	//them beside it rather than in ../Output.
	if (TestPartLabel()[0] != '\0')
	{
		cFile.Init();
		bResult = cFile.Read(szMachine);
		AssertTrue(bResult);
		szText.Init(cFile.Text());
		cFile.Kill();
		szText.Replace("\"../Output/", "\"");
		szName.Init();
		cFileUtil.GetFileName(&szName, szMachine);
		szMachine = TestKernalOutput(szName.Text());
		szName.Kill();
		cFile.Init(szText.Text());
		szText.Kill();
		AssertTrue(cFile.Write(szMachine));
		cFile.Kill();
	}

	pcMainboard->Init();
	szError.Init();
	bResult = pcMainboard->Read(szMachine, &szError);
	AssertString("", szError.Text());
	szError.Kill();
	if (bResult)
	{
		bResult = pcMainboard->PlugIn(pcHCP65);
		AssertTrue(bResult);
	}
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The board in iSocket, which must be of szType.
//
//////////////////////////////////////////////////////////////////////////
CHCP65Device* TestKernalBoard(CTestMainboard* pcMainboard, int iSocket, const char* szType)
{
	const char*	szIn;

	szIn = pcMainboard->GetBoardType(iSocket);
	AssertString(szType, szIn ? szIn : "");
	return pcMainboard->GetBoard(iSocket);
}


//////////////////////////////////////////////////////////////////////////
//
// The 16 bit value at *ppuiMemory, which is moved past it.
//
//////////////////////////////////////////////////////////////////////////
static uint16 TestKernalRead16(uint8** ppuiMemory)
{
	uint8*	puiMemory;

	puiMemory = *ppuiMemory;
	*ppuiMemory += 2;
	return (uint16)(puiMemory[0] | (puiMemory[1] << 8));
}


//////////////////////////////////////////////////////////////////////////
//
// The 32 bit value at *ppuiMemory, which is moved past it.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalRead32(uint8** ppuiMemory)
{
	uint32	uiLow;

	uiLow = TestKernalRead16(ppuiMemory);
	return uiLow | ((uint32)TestKernalRead16(ppuiMemory) << 16);
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's status as the W65C816 compiler lays SKernalStatus out: its
// members one after the other, none padded (each is 2 or 4 bytes, and a
// member is aligned to 2 bytes at most).
//
//////////////////////////////////////////////////////////////////////////
void TestKernalReadStatus(uint8* puiRAM, uint32 uiAddress, STestKernalStatus* psStatus)
{
	uint8*	p;

	p = &puiRAM[uiAddress];
	psStatus->uiState = TestKernalRead16(&p);
	psStatus->uiSDError = TestKernalRead16(&p);
	psStatus->uiFatCode = TestKernalRead16(&p);
	psStatus->uiFileSystem = TestKernalRead16(&p);
	psStatus->uiNumSectors = TestKernalRead32(&p);
	psStatus->uiNumClusters = TestKernalRead32(&p);
	psStatus->uiFreeClusters = TestKernalRead32(&p);
	psStatus->uiBootResult = TestKernalRead16(&p);
	psStatus->uiExitCode = TestKernalRead16(&p);
	psStatus->uiUserValue = TestKernalRead16(&p);
	psStatus->uiBootArguments = TestKernalRead16(&p);
	psStatus->uiSDCards = TestKernalRead16(&p);
	psStatus->uiSDSocket = TestKernalRead16(&p);
	psStatus->uiStrayInterrupts = TestKernalRead32(&p);
	psStatus->uiDevices = TestKernalRead32(&p);
	psStatus->uiBadDevices = TestKernalRead32(&p);
	psStatus->uiLoadedDrivers = TestKernalRead32(&p);
	psStatus->uiDriverError = TestKernalRead16(&p);
	psStatus->uiHeapPeak = TestKernalRead32(&p);
	psStatus->uiMainHeapPeak = TestKernalRead32(&p);
	psStatus->uiMainBanks = TestKernalRead16(&p);
	psStatus->uiProcessors = TestKernalRead16(&p);
	psStatus->uiMessages = TestKernalRead16(&p);
	psStatus->uiSatelliteDrivers = TestKernalRead16(&p);
	psStatus->uiTables = TestKernalRead16(&p);
	psStatus->uiClock = TestKernalRead16(&p);
	psStatus->uiClockRate = TestKernalRead32(&p);
}


//////////////////////////////////////////////////////////////////////////
//
// The clock rate the kernal measures on a processor at uiClockRate: it
// to the nearest kHz (Kernal/KernalInterrupts.h).
//
//////////////////////////////////////////////////////////////////////////
uint32 TestKernalClockRate(uint64 uiClockRate)
{
	return (uint32)(((uiClockRate + 500) / 1000) * 1000);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the start up has finished: the start up program ran (or
// couldn't), or the boot loader or the kernal stopped short (no main
// memory, no card, no volume, no OS.SYS, OS2.SYS or OS3.SYS).  Until the boot loader has
// cleared the status it is whatever MPU RAM held ($CC in fill mode, or
// what the last boot left before a reset).
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalIsDone(STestKernalStatus* psStatus)
{
	if (((psStatus->uiState >= TEST_KERNAL_STATE_BOOT_FAILED) && (psStatus->uiState <= TEST_KERNAL_STATE_NO_OS)) || (psStatus->uiState == TEST_KERNAL_STATE_NO_LATE) || (psStatus->uiState == TEST_KERNAL_STATE_NO_SELDOM))
	{
		return true;
	}
	return (psStatus->uiState > TEST_KERNAL_STATE_DEVICES_SCANNED) && (psStatus->uiState < TEST_KERNAL_STATE_MOUNTED);
}


//////////////////////////////////////////////////////////////////////////
//
// Builds an executable from its project, szProjectFile (as HCP65-IDE
// builds it; bMathTables as its MathTables), and puts it on the SD card
// image szImage as szName.
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalPutExe(const char* szImage, const char* szName, const char* szProjectFile, const char** aszLibraries, uint32 uiHeapSize, bool bMathTables, bool bExceptions)
{
	CHCP65ExeBuilder	cExe;
	CChars				szDebug;
	CChars				szKey;
	CChars				szMissing;
	CArrayUint8			aiCached;
	const char*			szFile;
	FILE*				pFile;
	bool				bBuilt;
	int64				iStart;
	size				i;

	//Its debug file in Output, named as the program's file is (\excepts.exe's Output/excepts.debug, \OS\INIT.EXE's
	//Output/INIT.debug).
	szFile = strrchr(szName, '\\');
	szDebug.Init(TEST_HCP65_OUTPUT)->Append(_FS_)->Append(szFile ? szFile + 1 : szName);
	szDebug.SetLength(szDebug.FindFromEnd('.'));
	szDebug.Append(".debug");

	//Built already in this run (the build cache): its bytes, debug file and map copied.
	szKey.Init("exe ")->Append(szProjectFile)->Append(" ")->Append((int)uiHeapSize)->Append(bMathTables ? " tables" : "")->Append(bExceptions ? " exceptions" : "");
	for (i = 0; aszLibraries && aszLibraries[i]; i++)
	{
		szKey.Append(" ")->Append(aszLibraries[i]);
	}
	aiCached.Init();
	if (TestKernalCacheRead(szKey.Text(), ".exe", &aiCached) || (TestKernalCacheClaim(szKey.Text(), ".exe") && TestKernalCacheRead(szKey.Text(), ".exe", &aiCached)))
	{
		AssertTrue(TestKernalCacheFetch(szKey.Text(), ".debug", szDebug.Text()));
		szDebug.SetLength(szDebug.FindFromEnd('.'));
		szDebug.Append(".map");
		AssertTrue(TestKernalCacheFetch(szKey.Text(), ".map", szDebug.Text()));
		bBuilt = FatPutFileOnImage(szImage, szName, aiCached.GetData(), aiCached.NumElements());
		AssertTrue(bBuilt);
		aiCached.Kill();
		szKey.Kill();
		szDebug.Kill();
		return bBuilt;
	}
	aiCached.Kill();

	cExe.Init();
	cExe.SetHeapSize(uiHeapSize);
	cExe.SetMathTables(bMathTables);
	cExe.SetExceptions(bExceptions);
	iStart = GetDebugMicroseconds();
	bBuilt = cExe.Build(TEST_HCP65_COMMON, TEST_HCP65_LIBRARIES, TEST_HCP65_USER, szProjectFile, aszLibraries);
	TestKernalBuilt(iStart);
	AssertString("", cExe.GetErrors());
	AssertTrue(bBuilt);
	if (bBuilt)
	{
		//Nothing it calls is missing: the linker would stub it with stp, and the program would stop where it calls it
		//(BootTest's KernalProgramID, from a HCP65/User unit its project didn't list, and Libc65's __MainArgv, declared
		//but not defined, were so).  Without the maths tables their routines may be: nothing it runs calls them.
		szMissing.Init();
		for (i = 0; i < cExe.NumMissing(); i++)
		{
			if (bMathTables || ((strcmp(cExe.GetMissing(i), "MathMult") != 0) && (strcmp(cExe.GetMissing(i), "MathInvertHigh") != 0)))
			{
				szMissing.Append(szMissing.Empty() ? "" : " ")->Append(cExe.GetMissing(i));
			}
		}
		AssertString("", szMissing.Text());
		szMissing.Kill();

		AssertTrue(cExe.GetDebugInfo()->WriteFile(szDebug.Text()));
		TestKernalCacheStore(szDebug.Text(), szKey.Text(), ".debug");

		//And its map, for a profile's functions (TestHCP65KernalProfile).  Written as the linker made it, its lines
		//ending in LF as hcp65build's maps do: in text mode Windows made them CR LF, and the profile's recorder,
		//finding no "Sections" line, had no functions.
		szDebug.SetLength(szDebug.FindFromEnd('.'));
		szDebug.Append(".map");
		pFile = fopen(szDebug.Text(), "wb");
		AssertTrue(pFile != NULL);
		if (pFile)
		{
			fputs(cExe.GetMap(), pFile);
			fclose(pFile);
		}
		TestKernalCacheStore(szDebug.Text(), szKey.Text(), ".map");

		AssertTrue(cExe.GetExecutableSize() > 0);
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("%s: %d bytes\n", szName, (int)cExe.GetExecutableSize());
		}
		bBuilt = FatPutFileOnImage(szImage, szName, cExe.GetExecutable(), cExe.GetExecutableSize());
		AssertTrue(bBuilt);

		//The bytes last: their file is what says the build is in the cache.
		szDebug.SetLength(szDebug.FindFromEnd('.'));
		szDebug.Append(".exe");
		pFile = fopen(szDebug.Text(), "wb");
		if (pFile)
		{
			fwrite(cExe.GetExecutable(), 1, cExe.GetExecutableSize(), pFile);
			fclose(pFile);
			TestKernalCacheStore(szDebug.Text(), szKey.Text(), ".exe");
		}
	}
	TestKernalCacheRelease(szKey.Text());
	szDebug.Kill();
	szKey.Kill();
	cExe.Kill();
	return bBuilt;
}


//////////////////////////////////////////////////////////////////////////
//
// Builds a driver from its project, szProjectFile, and puts it on the SD
// card image szImage as szName, and in Output by its file name (to compare
// with hcp65build's: Drivers\<Board>\<Board>.sln builds the same bytes).
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalPutDriver(const char* szImage, const char* szName, const char* szProjectFile)
{
	CHCP65DriverBuilder	cDriver;
	bool				bBuilt;
	size				i;
	FILE*				pFile;
	CChars				szCopy;
	CChars				szKey;
	CArrayUint8			aiCached;
	const char*			szFile;
	int64				iStart;

	//Built already in this run (the build cache): its bytes copied.
	szFile = strrchr(szName, '\\');
	szCopy.Init(TEST_HCP65_OUTPUT)->Append(_FS_);
	szCopy.Append(szFile ? szFile + 1 : szName);
	szKey.Init("driver ")->Append(szProjectFile);
	aiCached.Init();
	if (TestKernalCacheRead(szKey.Text(), ".drv", &aiCached) || (TestKernalCacheClaim(szKey.Text(), ".drv") && TestKernalCacheRead(szKey.Text(), ".drv", &aiCached)))
	{
		bBuilt = FatPutFileOnImage(szImage, szName, aiCached.GetData(), aiCached.NumElements());
		AssertTrue(bBuilt);
		AssertTrue(TestKernalCacheFetch(szKey.Text(), ".drv", szCopy.Text()));
		aiCached.Kill();
		szKey.Kill();
		szCopy.Kill();
		return bBuilt;
	}
	aiCached.Kill();

	cDriver.Init();
	iStart = GetDebugMicroseconds();
	bBuilt = cDriver.Build(TEST_HCP65_COMMON, TEST_HCP65_LIBRARIES, TEST_HCP65_KERNAL, szProjectFile);
	TestKernalBuilt(iStart);
	AssertString("", cDriver.GetErrors());
	AssertTrue(bBuilt);
	if (bBuilt)
	{
		AssertTrue(cDriver.GetModuleSize() > 0);
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("%s: %d bytes, imports", szName, (int)cDriver.GetModuleSize());
			for (i = 0; i < cDriver.GetLinker()->NumMissing(); i++)
			{
				printf(" %s", cDriver.GetLinker()->GetMissing(i));
			}
			printf("\n"); fflush(stdout);
		}
		if (getenv("TEST_HCP65_MAP"))
		{
			pFile = fopen(TestKernalOutput("Driver.map"), "wb");
			if (pFile)
			{
				fputs(cDriver.GetLinker()->GetMap(), pFile);
				fclose(pFile);
			}
		}
		bBuilt = FatPutFileOnImage(szImage, szName, cDriver.GetModule(), cDriver.GetModuleSize());
		AssertTrue(bBuilt);
		AssertTrue(cDriver.Write(szCopy.Text()));
		TestKernalCacheStore(szCopy.Text(), szKey.Text(), ".drv");
	}
	TestKernalCacheRelease(szKey.Text());
	szKey.Kill();
	szCopy.Kill();
	cDriver.Kill();
	return bBuilt;
}


//////////////////////////////////////////////////////////////////////////
//
// A 24 bit address in OS.SYS at uiAddress (a .long: the address and a
// zero byte).
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalImageLong(CHCP65KernalBuilder* pcOS, uint32 uiAddress)
{
	uint8*	puiLong;

	puiLong = pcOS->GetImageAt(uiAddress);
	if (!puiLong)
	{
		return 0;
	}
	return (uint32)puiLong[0] | ((uint32)puiLong[1] << 8) | ((uint32)puiLong[2] << 16);
}


//////////////////////////////////////////////////////////////////////////
//
// One of the kernal's export tables (Kernal/KernalExports.asm) as OS.SYS
// has it, szTable with szCount exports: each name is the symbol at its
// address in the kernal's link, so a driver that imports the name gets
// that symbol.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalExportTable(STestKernal* psKernal, const char* szTable, const char* szCount)
{
	uint8*	puiCount;
	uint32	uiTable;
	uint32	uiCount;
	uint32	uiAddress;
	uint32	uiSymbol;
	char*	szName;
	CChars	szWrong;
	uint32	uiNumExports;
	uint32	i;

	AssertTrue(psKernal->cOS.GetSymbol(szTable, &uiTable));
	AssertTrue(psKernal->cOS.GetSymbol(szCount, &uiCount));
	puiCount = psKernal->cOS.GetImageAt(uiCount);
	AssertTrue(puiCount != NULL);
	uiNumExports = puiCount ? ((uint32)puiCount[0] | ((uint32)puiCount[1] << 8)) : 0;
	AssertTrue(uiNumExports > 0);

	//The count (which the assembler works out) is right after the table: it counts all of it.
	AssertInt(uiTable + uiNumExports * 8, uiCount);

	szWrong.Init();
	for (i = 0; i < uiNumExports; i++)
	{
		szName = (char*)psKernal->cOS.GetImageAt(TestKernalImageLong(&psKernal->cOS, uiTable + i * 8));
		uiAddress = TestKernalImageLong(&psKernal->cOS, uiTable + i * 8 + 4);
		if (!szName || !psKernal->cOS.GetSymbol(szName, &uiSymbol) || (uiSymbol != uiAddress))
		{
			szWrong.Append(szName);
			szWrong.Append(" ");
		}
	}
	AssertString("", szWrong.Text());
	szWrong.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's two export tables: what a driver may call from its
// interrupt handler too, and what it calls only outside it (main memory's
// and the SD card's, which may reach seldom code: the bus rule).
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalExports(STestKernal* psKernal)
{
	TestKernalExportTable(psKernal, "_gauiKernalExports", "_guiKernalNumExports");
	TestKernalExportTable(psKernal, "_gauiKernalCallExports", "_guiKernalNumCallExports");
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes of the Intel HEX file szHexFile (in MathTables) from its
// lowest address, in puiDest.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalReadTable(const char* szHexFile, uint8* puiDest, uint32 uiLength)
{
	CIntelHex	cHex;
	CChars		szPath;
	bool		bResult;

	szPath.Init(TEST_HCP65_MATH_TABLES _FS_);
	szPath.Append(szHexFile);
	cHex.Init();
	bResult = cHex.Read(szPath.Text());
	AssertString("", cHex.GetError());
	AssertTrue(bResult);
	if (bResult)
	{
		AssertInt(uiLength, (uint32)(cHex.GetEndAddress() - cHex.GetLowAddress()));
		cHex.Fill(cHex.GetLowAddress(), uiLength, 0xFF, puiDest);
	}
	cHex.Kill();
	szPath.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The maths tables' files as one block, MULT then all of INVERT, into
// puiDest (HCP65_MATH_MULT_SIZE + HCP65_MATH_INVERT_SIZE bytes).
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalReadTables(uint8* puiDest)
{
	bool	bResult;

	bResult = TestKernalReadTable("MULT.HEX", puiDest, HCP65_MATH_MULT_SIZE);
	bResult &= TestKernalReadTable("INVERT.HEX", &puiDest[HCP65_MATH_MULT_SIZE], HCP65_MATH_INVERT_SIZE);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Output/szImage, a copy of the emulator's blank SD card image, with the
// kernal on it (Output/OS.SYS, OS2.SYS and OS3.SYS as \OS\OS.SYS,
// \OS\OS2.SYS and \OS\OS3.SYS) for the boot loader and the kernal to
// load.
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalCopyBlankCard(const char* szImage)
{
	CFileUtil	cFileUtil;
	bool		bResult;

	//TouchDir returns false when Output is already there (every run after the first).
	cFileUtil.TouchDir(TEST_HCP65_OUTPUT);
	AssertTrue(cFileUtil.IsDirectory(TEST_HCP65_OUTPUT));
	bResult = cFileUtil.Copy(TEST_HCP65_BLANK_SD_CARD, szImage);
	AssertTrue(bResult);
	bResult = bResult && FatPutDiskFileOnImage(szImage, HCP65_OS_PATH, TEST_HCP65_OS_FILE);
	bResult = bResult && FatPutDiskFileOnImage(szImage, HCP65_LATE_PATH, TEST_HCP65_LATE_FILE);
	bResult = bResult && FatPutDiskFileOnImage(szImage, HCP65_SELDOM_PATH, TEST_HCP65_SELDOM_FILE);
	AssertTrue(bResult);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Makes szProgram, with uiArgument, the start up program of the SD card
// image szImage (its \OS\STARTUP.TXT), and gives where the status is
// (the boot loader's and then the kernal's: KERNAL_STATUS_ADDRESS).
//
//////////////////////////////////////////////////////////////////////////
void TestKernalSetStartUp(const char* szImage, const char* szProgram, uint16 uiArgument, uint32* puiStatus)
{
	char	szLine[128];

	snprintf(szLine, sizeof(szLine), "%s %u\r\n", szProgram, (unsigned int)uiArgument);
	AssertTrue(FatPutFileOnImage(szImage, TEST_HCP65_STARTUP_PATH, (uint8*)szLine, strlen(szLine)));
	*puiStatus = TEST_KERNAL_STATUS_ADDRESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Watches the debug port, loads the boot loader's ROM and resets the machine,
// its boards in place.  Fill mode: memory nothing wrote reads $CC (the
// kernal doesn't clear the banks it gives processes), so a program that
// relied on zeroed memory would fail.
//
//////////////////////////////////////////////////////////////////////////
void TestKernalStart(CHCP65* pcHCP65, STestKernal* psKernal)
{
	pcHCP65->GetDebugPort()->Watch(true);
	AssertTrue(pcHCP65->LoadROM(psKernal->cBoot.GetImage(), HCP65_ROM_SIZE));
	pcHCP65->SetMemoryFill(true);
	pcHCP65->Reset();
}


//////////////////////////////////////////////////////////////////////////
//
// The maths tables (\OS\Math\MULT.BIN and INVERT.BIN, from MathTables' HEX
// files) on the SD card image szImage.
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalPutTables(const char* szImage)
{
	uint8*	puiTables;
	bool	bResult;

	puiTables = (uint8*)malloc(HCP65_MATH_MULT_SIZE + HCP65_MATH_INVERT_SIZE);
	bResult = TestKernalReadTables(puiTables);
	bResult = bResult && FatPutFileOnImage(szImage, HCP65_MATH_MULT_PATH, puiTables, HCP65_MATH_MULT_SIZE);
	bResult = bResult && FatPutFileOnImage(szImage, HCP65_MATH_INVERT_PATH, &puiTables[HCP65_MATH_MULT_SIZE], HCP65_MATH_INVERT_SIZE);
	free(puiTables);
	AssertTrue(bResult);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Writes szImage, a card without a volume: uiSize zeros
// (TEST_HCP65_BLANK_CARD_SIZE unless given).
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalWriteZerosCard(const char* szImage, size uiSize = TEST_HCP65_BLANK_CARD_SIZE)
{
	uint8*	puiBlank;
	FILE*	pFile;
	bool	bResult;

	puiBlank = (uint8*)calloc(1, uiSize);
	pFile = fopen(szImage, "wb");
	bResult = puiBlank && pFile && (fwrite(puiBlank, 1, uiSize, pFile) == uiSize);
	bResult = pFile && (fclose(pFile) == 0) && bResult;
	free(puiBlank);
	AssertTrue(bResult);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Copies the blank SD card image to Output and puts boottest.exe (HCP65/BootTest),
// modplay.exe (HCP65/ModPlay), the sound board's driver (HCP65/Drivers/
// SoundBoard, \OS\Drivers\SOUND.DRV), the UART Board's (for the
// emulator, which has one), the song modplay plays and the maths tables
// (\OS\Math\MULT.BIN and INVERT.BIN, from MathTables' HEX files) on the copy,
// and boottest.exe as its start up program, its argument zero: the card
// modplay.exe is debugged on (BootCard.hcp65card) and HCP65-IDE's debugger
// checks copy, which every group that makes it leaves as that, whichever
// runs last.  Writes Output/BlankCard.img, the boot machine's card without
// a volume.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalPutFiles(void)
{
	static const char*	aszModPlayLibraries[] = { "StandardLib", "SupportLib", NULL };
	bool				bResult;
	uint32				uiStatus;

	if (!TestKernalCopyBlankCard(TEST_HCP65_BOOT_CARD_IMAGE))
	{
		return false;
	}

	//The boot machine's card without a volume.
	if (!TestKernalWriteZerosCard(TEST_HCP65_BLANK_CARD_IMAGE))
	{
		return false;
	}

	//boottest.exe loads the maths tables, so it is built without them; modplay.exe uses them.
	if (!TestKernalPutExe(TEST_HCP65_BOOT_CARD_IMAGE, TEST_HCP65_BOOT_PROGRAM_PATH, TEST_HCP65_BOOT_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false))
	{
		return false;
	}
	if (!TestKernalPutExe(TEST_HCP65_BOOT_CARD_IMAGE, "\\modplay.exe", TEST_HCP65_MODPLAY_PROGRAM, aszModPlayLibraries, MODPLAY_HEAP_SIZE, true))
	{
		return false;
	}
	if (!TestKernalPutDriver(TEST_HCP65_BOOT_CARD_IMAGE, TEST_HCP65_SOUND_DRIVER_PATH, TEST_HCP65_SOUND_DRIVER))
	{
		return false;
	}
	if (!TestKernalPutDriver(TEST_HCP65_BOOT_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER))
	{
		return false;
	}

	//boottest.exe runs the coprocessor template's squares.cop on the Coprocessor Board.
	if (!TestKernalPutDriver(TEST_HCP65_BOOT_CARD_IMAGE, TEST_HCP65_COPROC_DRIVER_PATH, TEST_HCP65_COPROC_DRIVER))
	{
		return false;
	}
	if (!TestKernalMakeCoprocessorImage(TEST_HCP65_COPROC_TEMPLATE_PROGRAM, TEST_HCP65_COPROC_TEMPLATE_IMAGE, false) || !FatPutDiskFileOnImage(TEST_HCP65_BOOT_CARD_IMAGE, TEST_HCP65_COPROC_TEMPLATE_PATH, TEST_HCP65_COPROC_TEMPLATE_IMAGE))
	{
		return false;
	}

	if (!TestKernalPutTables(TEST_HCP65_BOOT_CARD_IMAGE))
	{
		return false;
	}

	bResult = FatPutDiskFileOnImage(TEST_HCP65_BOOT_CARD_IMAGE, MODPLAY_FILE, TEST_HCP65_SONG);
	AssertTrue(bResult);
	if (bResult)
	{
		TestKernalSetStartUp(TEST_HCP65_BOOT_CARD_IMAGE, TEST_HCP65_BOOT_PROGRAM_PATH, 0, &uiStatus);
	}
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalAppend(CArrayUint8* pacDest, uint8* puiSource, uint32 uiLength)
{
	size	uiOld;

	uiOld = pacDest->NumElements();
	pacDest->Resize(uiOld + (size)uiLength);
	memcpy(pacDest->GetData() + uiOld, puiSource, uiLength);
}


//////////////////////////////////////////////////////////////////////////
//
// What modplay.exe should play in uiFrames frames: CModPlayer on the host
// with its settings, a block at a time, as left/right pairs.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalRenderSong(lsize uiFrames, CArrayUint8* pacFrames)
{
	CModPlayer		cPlayer;
	SModUnsigned8	sBlock;
	uint8			auiSamples[MODPLAY_BLOCK_FRAMES * 2];
	lsize			uiDone;
	lsize			uiBlock;
	lsize			i;

	DataIOInit();
	ObjectsInit();
	Ptr<CModSong> pcSong = LoadMOD(LT_Persistent, (char*)TEST_HCP65_SONG);
	AssertTrue(pcSong.IsNotNull());
	if (pcSong.IsNotNull())
	{
		cPlayer.Init(pcSong, MODPLAY_SAMPLE_RATE, MI_Nearest, 1.0);
		for (uiDone = 0; uiDone < uiFrames; uiDone += uiBlock)
		{
			uiBlock = ((uiFrames - uiDone) < MODPLAY_BLOCK_FRAMES) ? (uiFrames - uiDone) : MODPLAY_BLOCK_FRAMES;
			uiBlock = cPlayer.Render8(&sBlock, uiBlock);
			if (uiBlock == 0)
			{
				break;
			}
			for (i = 0; i < uiBlock; i++)
			{
				auiSamples[i * 2] = sBlock.auiLeft[i];
				auiSamples[i * 2 + 1] = sBlock.auiRight[i];
			}
			TestKernalAppend(pacFrames, auiSamples, (uint32)(uiBlock * 2));
		}
		cPlayer.Kill();
	}
	pcSong = NULL;
	ObjectsKill(false);
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
// An executable the kernal must refuse: its code (a few STPs) at uiAt, its
// UserStart there, where its heap is.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalMakeMisplacedExe(uint32 uiAt, CArrayUint8* pacDest)
{
	CAsm65Object		cObject;
	SAsm65Section*		psSection;
	SAsm65ObjectSymbol*	psSymbol;
	CMemoryFile*		pcMemoryFile;
	uint32				uiSection;
	bool				bResult;

	cObject.Init("Misplaced");
	uiSection = cObject.AddSection("segment0", "", ASK65_Data);
	psSection = cObject.GetSection(uiSection);
	psSection->bAt = true;
	psSection->uiAt = uiAt;
	psSection->bKeep = true;
	psSection->uiSize = 4;
	psSection->cBytes.Resize(4);
	memset(psSection->cBytes.GetData(), 0xDB, 4);
	psSymbol = cObject.GetSymbol(cObject.PutSymbol(HCP65_EXE_ENTRY_SYMBOL));
	psSymbol->iSection = -1;
	psSymbol->iValue = uiAt;
	psSymbol->eBinding = AB65_Global;

	pcMemoryFile = MemoryFile();
	pcMemoryFile->mbBasicFileMustFree = false;
	bResult = cObject.Write(pcMemoryFile);
	if (bResult)
	{
		pacDest->Resize((size)pcMemoryFile->GetBufferSize());
		memcpy(pacDest->GetData(), pcMemoryFile->GetBufferPointer(), (size)pcMemoryFile->GetBufferSize());
	}
	SafeKill(pcMemoryFile);
	cObject.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// An OS3.SYS the kernal must refuse, of 16 bytes: iCase 0 its section
// isn't the module's, 1 it is bigger than main memory, 2 it imports a name
// the kernal doesn't export, 3 a byte holds its own address.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalMakeBadSeldom(int iCase, CArrayUint8* pacDest)
{
	CAsm65Object		cObject;
	SAsm65Section*		psSection;
	SAsm65Relocation*	psRelocation;
	bool				bResult;

	cObject.Init("Module");
	psSection = cObject.GetSection(cObject.AddSection((iCase == 0) ? "text" : ASM65_MODULE_SECTION, "", ASK65_Text));
	psSection->bKeep = true;
	psSection->uiAlignment = 4;
	psSection->uiSize = (iCase == 1) ? 0xFF0000 : 16;
	psSection->cBytes.Resize(16);
	memset(psSection->cBytes.GetData(), 0, 16);
	if (iCase >= 2)
	{
		psRelocation = cObject.AddRelocation();
		psRelocation->uiSection = 0;
		psRelocation->uiOffset = 4;
		psRelocation->uiBytes = (iCase == 2) ? 3 : 1;
		psRelocation->bSigned = false;
		psRelocation->bRelative = false;
		psRelocation->uiForm = ASM65RF_Plain;
		if (iCase == 2)
		{
			psRelocation->iTargetSection = ASM65_TARGET_SYMBOL;
			psRelocation->uiTargetSymbol = cObject.PutSymbol("_KernalNowhere");
			psRelocation->iAddend = 0;
		}
		else
		{
			psRelocation->iTargetSection = 0;
			psRelocation->iAddend = 4;
		}
	}
	bResult = cObject.WriteBytes(pacDest);
	cObject.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Builds one of the two images, which must link with nothing stubbed (it
// is built without the maths tables, so nothing it links may read
// MathMult or MathInvert), and writes it to Output as szFile.  szMap is
// the link map's file, written when TEST_HCP65_MAP is set.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalBuildImage(CHCP65KernalBuilder* pcBuilder, const char* szFile, const char* szMap)
{
	CChars	szMissing;
	FILE*	pFile;
	bool	bBuilt;
	int64	iStart;

	iStart = GetDebugMicroseconds();
	bBuilt = pcBuilder->Build(TEST_HCP65_COMMON, TEST_HCP65_LIBRARIES, TEST_HCP65_KERNAL, TEST_HCP65_BOOT);
	TestKernalBuilt(iStart);
	AssertString("", pcBuilder->GetErrors());
	AssertTrue(bBuilt);
	if (getenv("TEST_HCP65_MAP") && pcBuilder->GetBuilder()->GetLinker())
	{
		//The link map, to find what is at an address (and what didn't fit, when the image couldn't be made).
		pFile = fopen(szMap, "wb");
		if (pFile)
		{
			fputs(pcBuilder->GetBuilder()->GetLinker()->GetMap(), pFile);
			fclose(pFile);
		}
	}
	if (!bBuilt)
	{
		return false;
	}
	szMissing.Init();
	pcBuilder->GetBuilder()->GetMissingNames(&szMissing);
	AssertString("", szMissing.Text());
	szMissing.Kill();
	AssertTrue(pcBuilder->Write(szFile));
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the kernal's link map lists szSymbol among its seldom symbols
// (OS3.SYS's), as " G szSymbol (".
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalIsSeldom(STestKernal* psKernal, const char* szSymbol)
{
	const char*	szMap;
	const char*	szSeldom;
	const char*	szEnd;
	const char*	szFound;
	CChars		szFind;

	szMap = psKernal->cOS.GetBuilder()->GetLinker()->GetMap();
	szSeldom = strstr(szMap, "\nSeldom symbols");
	if (!szSeldom)
	{
		return false;
	}
	szEnd = strstr(szSeldom, "\nSymbols");
	szFind.Init(" G ")->Append(szSymbol)->Append(" (");
	szFound = strstr(szSeldom, szFind.Text());
	szFind.Kill();
	return szFound && (!szEnd || (szFound < szEnd));
}


//////////////////////////////////////////////////////////////////////////
//
// szEntry, a seldom entry of the kernal, is reached through its trampoline
// in OS.SYS, a jml: its register entry's (szEntry.ax, or szEntry.axy with a
// value in Y too) if it has one, as a direct call uses that, else its own.
// Its address, or 0.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalSeldomTrampoline(STestKernal* psKernal, const char* szEntry)
{
	CChars	szName;
	uint32	uiAddress;
	bool	bFound;

	szName.Init(szEntry);
	szName.Append(".ax");
	bFound = psKernal->cOS.GetSymbol(szName.Text(), &uiAddress);
	if (!bFound)
	{
		szName.Append("y");
		bFound = psKernal->cOS.GetSymbol(szName.Text(), &uiAddress) || psKernal->cOS.GetSymbol(szEntry, &uiAddress);
	}
	szName.Kill();
	AssertTrue(bFound);
	if (!bFound)
	{
		return 0;
	}
	AssertTrue((uiAddress > 0x10000) && (uiAddress < HCP65_OS_CODE_END));
	AssertInt(ASM65_SELDOM_JML, psKernal->cOS.GetImageAt(uiAddress)[0]);
	return uiAddress;
}


//////////////////////////////////////////////////////////////////////////
//
// Builds the boot loader's ROM and the kernal, and writes them to
// Output/Boot.rom (which the emulator boots) and Output/OS.SYS (which
// TestKernalCopyBlankCard puts on every card).  The boot loader runs from
// banks 4 and 5, out of the kernal's way; the kernal's exports are right
// and its stubs and vectors are OS.SYS's first page, with ResetStub (its
// entry, a jml) first.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalBuild(STestKernal* psKernal)
{
	static const char*	aszEntries[TEST_HCP65_COP_ENTRIES] = { "", ".axy", ".ax", ".a" };
	CAsmLineTable*		pcLines;
	SAsmLineEntry*		psLine;
	CAsm65Image*		pcLayout;
	uint32				uiAddress;
	char				szName[64];
	size				k;
	int					i;
	int					j;

	if (!TestKernalBuildImage(&psKernal->cBoot, TEST_HCP65_BOOT_ROM, TestKernalOutput("Boot.map")) ||
		!TestKernalBuildImage(&psKernal->cOS, TEST_HCP65_OS_FILE, TestKernalOutput("Kernal.map")))
	{
		return false;
	}
	AssertTrue(psKernal->cBoot.GetCodeEnd() > HCP65_BOOT_TEXT);
	AssertTrue(psKernal->cBoot.GetCodeEnd() <= HCP65_BOOT_END);
	//The boot loader only reads: its own refusing ways into the FAT write path (Boot.cpp) keep BaseLib's out.
	AssertFalse(psKernal->cBoot.GetSymbol("_CFatFile__Write", &uiAddress));
	AssertFalse(psKernal->cBoot.GetSymbol("_CFatVolume__CreateDirectory__FPKc", &uiAddress));
	AssertTrue(psKernal->cBoot.GetSymbol("_main", &uiAddress));
	AssertTrue(uiAddress >= HCP65_BOOT_TEXT);
	AssertTrue(psKernal->cOS.GetCodeEnd() > 0x10000);
	AssertTrue(psKernal->cOS.GetCodeEnd() <= HCP65_OS_CODE_END);
	AssertInt(ASM65_SELDOM_JML, psKernal->cOS.GetImage()[0]);
	AssertInt(HCP65_OS_SIZE, psKernal->cOS.GetImageSize());
	//Its late code (OS2.SYS) is in bank 7 below the remap table's pages, and the rest of the start up is in it.
	AssertTrue(psKernal->cOS.GetSymbol("__late_start", &uiAddress));
	AssertLong(HCP65_LATE_START, uiAddress);
	AssertTrue(psKernal->cOS.GetSymbol("__late_end", &uiAddress));
	AssertTrue((uiAddress > HCP65_LATE_START) && (uiAddress <= HCP65_LATE_END));
	AssertTrue(psKernal->cOS.GetSymbol("_KernalLate", &uiAddress));
	AssertTrue((uiAddress >= HCP65_LATE_START) && (uiAddress < HCP65_LATE_END));
	AssertTrue(psKernal->cOS.GetSymbol("_main", &uiAddress));
	AssertTrue(uiAddress < HCP65_OS_CODE_END);
	//Its seldom code (OS3.SYS) is a module the rest calls through trampolines in OS.SYS: a seldom entry's address is
	//its trampoline's.
	psKernal->uiSeldomBanks = (psKernal->cOS.GetBuilder()->GetLinker()->GetSeldomSize() + 0xFFFF) >> 16;
	AssertTrue(psKernal->uiSeldomBanks > 0);
	AssertTrue(psKernal->cOS.GetBuilder()->GetLinker()->NumSeldomTrampolines() > 0);
	//The seldom entries (HCP65Kernal.vcxproj's SeldomEntries, as the builder read them): the program calls, the rare
	//file and system calls, the card's volume, and BaseLib's FAT write path, compiled C++ reached through its ways in
	//(FAT_WRITE_ENTRY).  The read path, the FAT assembly, stays in OS.SYS; and the clock's reading, which only the write
	//path's dates use, is seldom too.
	pcLayout = psKernal->cOS.GetLayout();
	AssertString(HCP65_LATE_FILE, pcLayout->GetLateFile());
	AssertInt(HCP65_LATE_START, pcLayout->GetLateStart());
	AssertInt(HCP65_LATE_END, pcLayout->GetLateEnd());
	AssertString(HCP65_SELDOM_FILE, pcLayout->GetSeldomFile());
	AssertTrue(pcLayout->NumSeldomEntries() >= 9);
	for (k = 0; k < pcLayout->NumSeldomEntries(); k++)
	{
		TestKernalSeldomTrampoline(psKernal, pcLayout->GetSeldomEntry(k));
	}
	psKernal->uiSeldomJump = TestKernalSeldomTrampoline(psKernal, "_KernalCallProgram");
	AssertTrue(psKernal->cOS.GetSymbol("_KernalMainCopy__FPhPKhjj.axssy", &psKernal->uiMainCopy));
	AssertTrue(psKernal->cOS.GetSymbol("_KernalMainCopyRows__FPC15SKernalCopyRows.ax", &psKernal->uiMainCopyRows));
	AssertTrue(psKernal->cOS.GetSymbol("_guiKernalTicks", &psKernal->uiTicks));
	AssertTrue(psKernal->cOS.GetSymbol("_gbKernalCopies", &psKernal->uiNmiCopies));
	AssertTrue(psKernal->cOS.GetSymbol("_CFatFile__Read", &uiAddress));
	AssertTrue((uiAddress > 0x10000) && (uiAddress < HCP65_OS_CODE_END));
	AssertFalse(TestKernalIsSeldom(psKernal, "_CFatFile__Read"));
	AssertFalse(TestKernalIsSeldom(psKernal, "_CFatVolume__GetFileEntry"));
	AssertTrue(TestKernalIsSeldom(psKernal, "_CFatFile__Write"));
	AssertTrue(TestKernalIsSeldom(psKernal, "_CFatFile__FlushCacheUpdateAccess"));
	AssertTrue(TestKernalIsSeldom(psKernal, "_CFatVolume__CreateDirectory__FPKc"));
	AssertTrue(TestKernalIsSeldom(psKernal, "_FatSetModifyDateTime__FPC21SFatRawDirectoryEntry"));
	AssertTrue(TestKernalIsSeldom(psKernal, "_KernalClockNow"));
	TestKernalExports(psKernal);

	//Start.asm's lines are in the line table, as the C++ units' are, so a debugger can stop at them: the native
	//vectors at $FFE4 are its data.
	pcLines = psKernal->cOS.GetBuilder()->GetLineTable();
	psLine = pcLines->FindLine(0xFFE4);
	AssertTrue(psLine != NULL);
	if (psLine)
	{
		AssertTrue(strstr(pcLines->GetFile(psLine->uiFile), "Start.asm") != NULL);
	}

	//What the kernal tests use of the builds from here on is the images and __end: their compilers are freed, so that
	//the programs the tests build don't run beside two whole programs' units, objects and links.
	psKernal->uiKernalEnd = 0;
	AssertTrue(psKernal->cOS.GetSymbol("__end", &psKernal->uiKernalEnd));
	for (i = 0; i < 2; i++)
	{
		for (j = 0; j < TEST_HCP65_COP_ENTRIES; j++)
		{
			snprintf(szName, sizeof(szName), "%s%s", (i == 0) ? "_KernalMapHeapBanks__Fmj" : "_KernalUnmapHeapBanks__Fmj", aszEntries[j]);
			psKernal->auiHeapBanks[i][j] = 0;
			psKernal->cOS.GetSymbol(szName, &psKernal->auiHeapBanks[i][j]);
		}
		AssertTrue(psKernal->auiHeapBanks[i][0] != 0);
	}
	psKernal->uiScreenImages = 0;
	AssertTrue(psKernal->cOS.GetSymbol("_gasKernalScreenImages", &psKernal->uiScreenImages));
	psKernal->uiCopCall = 0;
	AssertTrue(psKernal->cOS.GetSymbol("_KernalCopCall", &psKernal->uiCopCall));
	psKernal->uiEnterUser = 0;
	AssertTrue(psKernal->cOS.GetSymbol("_KernalEnterUser", &psKernal->uiEnterUser));
	AssertTrue(psKernal->cOS.GetBuilder()->GetDebugInfo()->WriteFile(TEST_HCP65_KERNAL_DEBUG));
	psKernal->cBoot.Release();
	psKernal->cOS.Release();
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs uiCycles like CHCP65::Run, but each time a COP enters the kernal
// (a breakpoint at its vector) steps the call: one that maps or unmaps
// heap banks is timed from the vector to back in user mode.
//
//////////////////////////////////////////////////////////////////////////
void TestKernalRunTimingCops(CHCP65* pcHCP65, STestKernal* psKernal, uint64 uiCycles, STestCopTimes* psTimes)
{
	uint64	uiDone;
	uint64	uiStart;
	uint64	uiTook;
	uint32	uiAddress;
	int		iKind;
	int		iSteps;
	int		i;
	int		iEntry;
	uint16	uiA;
	uint16	uiX;
	uint16	uiY;

	uiDone = 0;
	while (uiDone < uiCycles)
	{
		uiDone += pcHCP65->Run(uiCycles - uiDone);
		if (!pcHCP65->IsAtBreakpoint())
		{
			break;
		}

		psTimes->uiCops++;
		uiStart = pcHCP65->NumCycles();
		iKind = -1;
		for (iSteps = 0; (iSteps < TEST_HCP65_COP_MAX_STEPS) || (iKind >= 0); iSteps++)
		{
			uiDone += pcHCP65->Run(1);
			if (!pcHCP65->IsKernelMode() || pcHCP65->IsStopped())
			{
				break;
			}
			uiAddress = pcHCP65->GetMPU()->GetProgramAddress();
			for (i = 0; i < 2 * TEST_HCP65_COP_ENTRIES; i++)
			{
				if ((psKernal->auiHeapBanks[i / TEST_HCP65_COP_ENTRIES][i % TEST_HCP65_COP_ENTRIES] == uiAddress) && (uiAddress != 0))
				{
					iKind = i / TEST_HCP65_COP_ENTRIES;
					iEntry = i % TEST_HCP65_COP_ENTRIES;
					uiA = pcHCP65->GetMPU()->GetC();
					uiX = pcHCP65->GetMPU()->GetX();
					uiY = pcHCP65->GetMPU()->GetY();
				}
			}
		}
		if ((iKind >= 0) && !pcHCP65->IsKernelMode())
		{
			uiTook = pcHCP65->NumCycles() - uiStart;
			if ((psTimes->auiCount[iKind] == 0) || (uiTook < psTimes->auiLeast[iKind]))
			{
				psTimes->auiLeast[iKind] = uiTook;
			}
			if (uiTook > psTimes->auiMost[iKind])
			{
				psTimes->auiMost[iKind] = uiTook;
			}
			if (getenv("TEST_HCP65_VERBOSE"))
			{
				printf("%s entry %d A $%04X X $%04X Y $%04X: %u cycles\n", (iKind == 0) ? "map" : "unmap", iEntry, uiA, uiX, uiY, (unsigned int)uiTook);
			}
			psTimes->auiTotal[iKind] += uiTook;
			psTimes->auiCount[iKind]++;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// An NMI as the boot loader copies OS.SYS's stubs and vectors over its
// own must not be taken: half of them are the boot loader's.  The machine
// is started TEST_HCP65_VECTORS_NMIS times at the board's clock, a break
// input's NMI (it is latched and masked as the timer's tick is) raised a
// little further through the copy each time, and OS.SYS mounts the card
// every time.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalBootVectors(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	STestKernalStatus	sStatus;
	uint8*				puiRAM;
	uint8*				puiPage;
	int					iPart;
	int					iNMI;
	int					i;

	cHCP65.Init(HCP65_DEFAULT_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_BOOT_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	puiRAM = cHCP65.GetMPURAM();
	puiPage = psKernal->cOS.GetImageAt(TEST_HCP65_VECTORS_PAGE);
	iPart = 0;
	for (iNMI = 0; iNMI < TEST_HCP65_VECTORS_NMIS; iNMI++)
	{
		if (iNMI == 0)
		{
			TestKernalStart(&cHCP65, psKernal);
		}
		else
		{
			cHCP65.Reset();
		}
		memset(&puiRAM[TEST_KERNAL_STATUS_ADDRESS], 0, sizeof(uint16));	//The last start's state.
		sStatus.uiState = 0;
		for (i = 0; (i < TEST_HCP65_MAX_RUNS) && (sStatus.uiState != TEST_KERNAL_STATE_MOUNTED); i++)
		{
			cHCP65.Run(TEST_HCP65_VECTORS_RUN_CYCLES);
			TestKernalReadStatus(puiRAM, TEST_KERNAL_STATUS_ADDRESS, &sStatus);
		}
		AssertInt(TEST_KERNAL_STATE_MOUNTED, sStatus.uiState);

		//The boot loader says it has started OS.SYS just before it copies the page.
		for (i = 0; (i < TEST_HCP65_VECTORS_STEPS) && (sStatus.uiState == TEST_KERNAL_STATE_MOUNTED); i++)
		{
			cHCP65.Run(TEST_HCP65_VECTORS_STEP_CYCLES);
			TestKernalReadStatus(puiRAM, TEST_KERNAL_STATUS_ADDRESS, &sStatus);
		}
		AssertInt(TEST_KERNAL_STATE_OS_STARTED, sStatus.uiState);
		cHCP65.Run(1 + iNMI * TEST_HCP65_VECTORS_NMI_CYCLES);
		if ((memcmp(&puiRAM[TEST_HCP65_VECTORS_PAGE], puiPage, 4) == 0) && (memcmp(&puiRAM[TEST_HCP65_VECTORS_PAGE], puiPage, 0x100) != 0))
		{
			iPart++;
		}
		cHCP65.SetBreak(3);

		for (i = 0; (i < TEST_HCP65_MAX_RUNS) && (sStatus.uiState != TEST_KERNAL_STATE_MOUNTED); i++)
		{
			cHCP65.Run(TEST_HCP65_VECTORS_RUN_CYCLES);
			TestKernalReadStatus(puiRAM, TEST_KERNAL_STATUS_ADDRESS, &sStatus);
		}
		AssertInt(TEST_KERNAL_STATE_MOUNTED, sStatus.uiState);
	}
	AssertTrue(iPart >= TEST_HCP65_VECTORS_NMIS / 2);	//The page was half copied at most of the NMIs.

	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Boots the boot loader's ROM with the sound boards and the SD Card
// Board (holding Output/SDCard.img, a copy of the emulator's blank
// Input/SDCard.img with OS.SYS, \boottest.exe as the start up program,
// modplay.exe, Space Debris and the maths tables on it, not written back)
// and checks that the boot loader loaded OS.SYS and the kernal found the
// boards, mounted the FAT32 volume and ran boottest.exe in user mode,
// which loaded the maths tables to main memory and ran modplay.exe as a
// second process: it played the first TEST_MODPLAY_SECONDS of the song
// through the sound board as CModPlayer does on the host.  The emulator
// boots Output/Boot.rom (TestKernalBuild's) and Output/SDCard.img (where
// boottest.exe's argument is zero: modplay.exe plays the whole song).
// Then boots a copy of the card whose modplay.exe is where its heap would
// be, which the kernal refuses to load.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalBoot(STestKernal* psKernal)
{
	static const int	aiNoSeldom[6] = { TEST_KERNAL_LOAD_NOT_FOUND, TEST_KERNAL_LOAD_BAD_FILE, TEST_KERNAL_LOAD_BAD_FILE, TEST_KERNAL_LOAD_NO_MEMORY, TEST_KERNAL_LOAD_MISSING_EXPORT, TEST_KERNAL_LOAD_BAD_RELOCATION };
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65Audio*		pcAudio;
	CHCP65Audio*		pcAudio2;
	SHCP65DebugDriver	sDriver;
	uint32				uiKernalEnd;
	CHCP65SDCard*		pcSDCard;
	CTestStrayDevice*	pcStray;
	CHCP65CoprocessorBoard*	pcCoprocessors;
	CHCP65DebugPort*	pcPort;
	EDebugProcessEvent	eEvent;
	SDebugProcess		sProcess;
	STestKernalStatus	sStatus;
	CArrayUint8			acPlayed;
	CArrayUint8			acExpected;
	CArrayUint8			acMisplaced;
	CFileUtil			cFileUtil;
	uint8				auiFrames[0x1000 * 2];
	uint32				uiStatus;
	uint32				uiSeconds;
	char				szSeconds[16];
	uint64				uiRunCycles;
	uint32				uiFrames;
	uint32				uiFirstDifference;
	uint32				uiExpectedFrames;
	uint32				uiHeapBanks;
	uint32				uiUnusedBank;
	uint8*				puiRAM;
	uint8*				puiMain;
	uint8*				puiROM;
	uint8*				puiPlayed;
	uint8*				puiTables;
	STestCopTimes		sCopTimes;
	int					i;
	bool				bSilence;
	bool				bTimeCops;

	if (!TestKernalPutFiles())
	{
		return;
	}

	//boottest.exe's argument is the seconds modplay.exe plays.
	//TEST_MODPLAY_SECONDS, TEST_HCP65_RUN_CYCLES and TEST_HCP65_CLOCK (environment) override them, to time modplay.exe
	//(at the board's 20000000 it must keep the sound board fed, or what it plays won't match).
	uiSeconds = getenv("TEST_MODPLAY_SECONDS") ? (uint32)atoi(getenv("TEST_MODPLAY_SECONDS")) : TEST_MODPLAY_SECONDS;
	uiRunCycles = getenv("TEST_HCP65_RUN_CYCLES") ? (uint64)atoll(getenv("TEST_HCP65_RUN_CYCLES")) : TEST_HCP65_RUN_CYCLES;
	TestKernalSetStartUp(TEST_HCP65_BOOT_CARD_IMAGE, TEST_HCP65_BOOT_PROGRAM_PATH, (uint16)uiSeconds, &uiStatus);

	cHCP65.Init(getenv("TEST_HCP65_CLOCK") ? (uint64)atoll(getenv("TEST_HCP65_CLOCK")) : TEST_HCP65_CLOCK_RATE);
	//The kernal brings up each socket's card and mounts the first volume it finds: socket 0's card has none.
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_BOOT_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcAudio = (CHCP65Audio*)TestKernalBoard(&cMainboard, TEST_HCP65_AUDIO_SOCKET, HCP65_AUDIO_NAME);
	pcAudio2 = (CHCP65Audio*)TestKernalBoard(&cMainboard, TEST_HCP65_AUDIO2_SOCKET, HCP65_AUDIO_NAME);
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	pcStray = (CTestStrayDevice*)TestKernalBoard(&cMainboard, TEST_HCP65_STRAY_SOCKET, TEST_HCP65_STRAY_TYPE);
	pcCoprocessors = (CHCP65CoprocessorBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_BOOT_COPROC_SOCKET, HCP65_COPROCESSOR_BOARD_NAME);
	pcPort = cHCP65.GetDebugPort();
	AssertInt(TEST_HCP65_BLANK_CARD_SIZE / 512, pcSDCard->NumSectors(0));
	TestKernalStart(&cHCP65, psKernal);

	//The sound board's frames are taken as they are played: it keeps no more than 64K of them.
	acPlayed.Init();
	puiRAM = cHCP65.GetMPURAM();
	memset(&sCopTimes, 0, sizeof(sCopTimes));
	bTimeCops = getenv("TEST_HCP65_TIME_COP") != NULL;
	if (bTimeCops)
	{
		cHCP65.GetModeBreakpoints(true)->Add(TEST_HCP65_COP_ENTRY, true);
	}
	for (i = 0; i < (int)(TEST_HCP65_MAX_RUNS * (TEST_HCP65_RUN_CYCLES / uiRunCycles)); i++)
	{
		if (bTimeCops)
		{
			TestKernalRunTimingCops(&cHCP65, psKernal, uiRunCycles, &sCopTimes);
		}
		else
		{
			cHCP65.Run(uiRunCycles);
		}
		do
		{
			uiFrames = pcAudio->ReadFrames(auiFrames, 0x1000);
			TestKernalAppend(&acPlayed, auiFrames, uiFrames * 2);
		}
		while (uiFrames > 0);
		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);

		//Once modplay plays (a process with interrupts on), the stray device is enabled and starts interrupting.  Modplay
		//spends nearly all its time in the kernal waiting for the sound board, so this doesn't wait for a run to end in
		//user mode: the dispatch resets the stray device whichever mode the interrupt finds the processor in.
		if (pcAudio->IsEnabled() && (cHCP65.GetProcessID() == 0xFE) && (cHCP65.GetDeviceEnables() & (1u << TEST_HCP65_STRAY_SOCKET)) == 0)
		{
			pcStray->Arm();
			cHCP65.SetDeviceEnables(cHCP65.GetDeviceEnables() | (1u << TEST_HCP65_STRAY_SOCKET));
			cHCP65.UpdateInterrupts();
		}
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("run %d: state %d (boot %d, exit %d, arguments %d), process $%02X, depth %d, kernel %d, PC $%06X, sound %s, counter $%04X, frames %d\n", i, sStatus.uiState, sStatus.uiBootResult, sStatus.uiExitCode, sStatus.uiBootArguments, cHCP65.GetProcessID(), cHCP65.GetInterruptDepth(), cHCP65.IsKernelMode(), cHCP65.GetMPU()->GetProgramAddress(), pcAudio->IsEnabled() ? "on" : "off", pcAudio->GetCounter(), (int)(acPlayed.NumElements() / 2));
			fflush(stdout);
		}
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}

	AssertFalse(cHCP65.IsStopped());
	AssertTrue(cHCP65.IsNativeLatched());
	AssertTrue(cHCP65.IsKernelMode());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(0, sStatus.uiSDError);
	AssertInt(0, sStatus.uiFatCode);
	AssertInt(TEST_KERNAL_FAT32, sStatus.uiFileSystem);
	AssertInt(pcSDCard->NumSectors(TEST_HCP65_CARD_SOCKET), sStatus.uiNumSectors);
	AssertInt((1 << 0) | (1 << TEST_HCP65_CARD_SOCKET), sStatus.uiSDCards);
	AssertInt(TEST_HCP65_CARD_SOCKET, sStatus.uiSDSocket);
	AssertTrue(sStatus.uiNumClusters >= 65525);
	AssertTrue(sStatus.uiFreeClusters <= sStatus.uiNumClusters);
	AssertTrue(pcSDCard->NumSectorsRead() > 0);
	AssertInt(0, pcSDCard->NumSectorsWritten());

	//The kernal never used main memory while the SD Card Board's DMA had it, and reset the stray device.
	AssertFalse(cHCP65.IsContention());
	AssertInt(1 << TEST_HCP65_STRAY_SOCKET, sStatus.uiStrayInterrupts);

	//The scan found the boards (the memory board too) by their device ROMs, and the stray device's blank ROM unrecognised.
	AssertInt((1 << TEST_HCP65_SD_SOCKET) | (1 << TEST_HCP65_AUDIO_SOCKET) | (1 << TEST_HCP65_AUDIO2_SOCKET) | (1 << TEST_HCP65_MEMORY_SOCKET) | (1 << TEST_HCP65_BOOT_COPROC_SOCKET), sStatus.uiDevices);
	AssertInt(1 << TEST_HCP65_STRAY_SOCKET, sStatus.uiBadDevices);

	//The sound boards' driver was loaded from \OS\Drivers\SOUND.DRV once and drives both (the SD Card Board's is in the
	//ROM); modplay.exe played through the first, with the device calls.  The debug port was told
	//where the driver went, after the kernal, and (watched) stopped the run before the driver ran.  The Coprocessor
	//Board's, COPROC.DRV, was loaded after it.
	AssertInt(0, sStatus.uiDriverError);
	AssertInt((1 << TEST_HCP65_AUDIO_SOCKET) | (1 << TEST_HCP65_AUDIO2_SOCKET) | (1 << TEST_HCP65_BOOT_COPROC_SOCKET), sStatus.uiLoadedDrivers);
	AssertSize(2, pcPort->NumDrivers());
	AssertString(TEST_HCP65_COPROC_DRIVER_PATH, pcPort->GetDriver(1)->szName);
	AssertInt(TEST_HCP65_BOOT_COPROC_SOCKET, pcPort->GetDriver(1)->uiSlot);
	uiKernalEnd = psKernal->uiKernalEnd;
	AssertString(TEST_HCP65_SOUND_DRIVER_PATH, pcPort->GetDriver(0)->szName);
	AssertInt(TEST_HCP65_AUDIO_SOCKET, pcPort->GetDriver(0)->uiSlot);
	AssertTrue(pcPort->GetDriver(0)->uiAddress >= uiKernalEnd);
	AssertTrue(pcPort->GetDriver(0)->uiSize > 0);
	AssertTrue(pcPort->GetDriver(0)->uiAddress + pcPort->GetDriver(0)->uiSize <= 0x070000);
	AssertTrue(pcPort->TakeDriverEvent(&sDriver));
	AssertInt(pcPort->GetDriver(0)->uiAddress, sDriver.uiAddress);
	AssertTrue(pcPort->TakeDriverEvent(&sDriver));
	AssertInt(pcPort->GetDriver(1)->uiAddress, sDriver.uiAddress);
	AssertFalse(pcPort->TakeDriverEvent(&sDriver));
	AssertTrue(pcStray->IsQuiet());

	//The debug port was told where the seldom code (OS3.SYS) went, the start of a main memory bank, and (watched) the
	//run stopped before it ran.
	AssertTrue(pcPort->GetSeldom() != NULL);
	if (pcPort->GetSeldom())
	{
		AssertString(HCP65_SELDOM_PATH, pcPort->GetSeldom()->szName);
		AssertIntHex(0, pcPort->GetSeldom()->uiAddress & 0xFFFF);
		AssertTrue(pcPort->GetSeldom()->uiAddress >= 0x200000);	//Kernel mode reaches main memory from $200000.
		AssertTrue(pcPort->GetSeldom()->uiSize > 0);
		AssertTrue(pcPort->GetSeldom()->uiSize <= psKernal->uiSeldomBanks * 0x10000);
	}
	AssertTrue(pcPort->TakeSeldomEvent(&sDriver));
	AssertFalse(pcPort->TakeSeldomEvent(&sDriver));

	//boottest.exe ran squares.cop on the coprocessor (BootCheckCoprocessor; it exits with 600 and the step if the job
	//went wrong), which ran, and closing it stopped it.
	AssertTrue(pcCoprocessors->GetMPU(0)->NumCycles() > 0);
	AssertFalse(pcCoprocessors->IsRunning(0));
	snprintf(szSeconds, sizeof(szSeconds), "%u", (unsigned int)uiSeconds);
	AssertInt((int)strlen(szSeconds), (int)sStatus.uiBootArguments);

	//boottest.exe ran in user mode (process $FF), multiplied and divided with the tables, gave the kernal 300 * 200 / 3
	//and ran modplay.exe (process $FE), whose exit code it exited with; the kernal is back in kernel mode.
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(MODPLAY_EXIT_SUCCESS, sStatus.uiExitCode);

	//The kernal's heap (MPU RAM's bank 6) was enough, and its main memory heap held the SD card's bounce buffer.  The
	//Memory Board is window 1: 64 banks.
	AssertTrue(sStatus.uiHeapPeak > 0);
	AssertTrue(sStatus.uiHeapPeak < TEST_KERNAL_MPU_HEAP_SIZE);
	AssertTrue(sStatus.uiMainHeapPeak >= 512);
	AssertInt(64, sStatus.uiMainBanks);
	AssertInt(1, sStatus.uiProcessors);
	AssertInt(0, sStatus.uiMessages);
	AssertInt(0, sStatus.uiSatelliteDrivers);
	AssertInt(0, sStatus.uiTables);
	AssertInt(TEST_KERNAL_CLOCK_SET, sStatus.uiClock);
	AssertLong(TestKernalClockRate(cHCP65.GetClockRate()), sStatus.uiClockRate);	//Measured at the boot, 4GHz unless TEST_HCP65_CLOCK.
	if (getenv("TEST_HCP65_VERBOSE"))
	{
		printf("kernal heap peak %u bytes, main memory heap peak %u bytes\n", (unsigned int)sStatus.uiHeapPeak, (unsigned int)sStatus.uiMainHeapPeak);
	}
	if (bTimeCops)
	{
		cHCP65.GetModeBreakpoints(true)->Remove(TEST_HCP65_COP_ENTRY);
		printf("%u COPs\n", (unsigned int)sCopTimes.uiCops);
		for (i = 0; i < 2; i++)
		{
			printf("%s banks: %u calls, cycles from the COP vector to user mode: least %u, mean %u, most %u\n", (i == 0) ? "map" : "unmap", (unsigned int)sCopTimes.auiCount[i], (unsigned int)sCopTimes.auiLeast[i], sCopTimes.auiCount[i] ? (unsigned int)(sCopTimes.auiTotal[i] / sCopTimes.auiCount[i]) : 0, (unsigned int)sCopTimes.auiMost[i]);
		}
		fflush(stdout);
		AssertTrue(sCopTimes.auiCount[0] > 0);
		AssertTrue(sCopTimes.auiCount[1] > 0);
	}

	//The kernal doesn't clear main memory: a bank no process was given still holds the fill byte.  Processes are given
	//banks from the lowest and the main memory heap and the seldom code take them from the highest (window 1's top), so
	//the bank below theirs is one.
	uiHeapBanks = (sStatus.uiMainHeapPeak + 0xFFFF) >> 16;
	uiUnusedBank = HCP65_MEMORY_WINDOW_SIZE + ((sStatus.uiMainBanks - uiHeapBanks - psKernal->uiSeldomBanks - 1) << 16);
	AssertInt(HCP65_DEBUG_FILL_BYTE, *cHCP65.MainMemoryAt(uiUnusedBank));
	AssertInt(HCP65_DEBUG_FILL_BYTE, *cHCP65.MainMemoryAt(uiUnusedBank + 0xFFFF));
	AssertInt(20000, sStatus.uiUserValue);
	AssertInt(0xFF, cHCP65.GetProcessID());
	AssertInt(1, cHCP65.GetInterruptDepth());

	//The kernal told the debug port of each process, in order: boottest.exe ($FF) started, boottest.exe again as the child that
	//checks it can't open the sound board ($FE) started and ended, then as the children whose stack grows too far and
	//that writes through NULL (each $FE, ended by the kernal with exit code 0), modplay.exe ($FE) started and ended, then
	//boottest.exe ended with modplay.exe's exit code.  Each start stopped a Run, which went on in the next.
	AssertTrue(pcPort->TakeEvent(&eEvent, &sProcess));
	AssertInt(DPE_Started, eEvent);
	AssertInt(0xFF, sProcess.uiProcess);
	AssertString(TEST_HCP65_BOOT_PROGRAM_PATH, sProcess.szName);
	for (i = 0; i < 3; i++)
	{
		AssertTrue(pcPort->TakeEvent(&eEvent, &sProcess));
		AssertInt(DPE_Started, eEvent);
		AssertInt(0xFE, sProcess.uiProcess);
		AssertString(TEST_HCP65_BOOT_PROGRAM_PATH, sProcess.szName);
		AssertTrue(pcPort->TakeEvent(&eEvent, &sProcess));
		AssertInt(DPE_Ended, eEvent);
		AssertInt(0xFE, sProcess.uiProcess);
		AssertInt(0, sProcess.iExitCode);
	}
	AssertTrue(pcPort->TakeEvent(&eEvent, &sProcess));
	AssertInt(DPE_Started, eEvent);
	AssertInt(0xFE, sProcess.uiProcess);
	AssertString("\\modplay.exe", sProcess.szName);
	AssertTrue(pcPort->TakeEvent(&eEvent, &sProcess));
	AssertInt(DPE_Ended, eEvent);
	AssertInt(0xFE, sProcess.uiProcess);
	AssertInt(MODPLAY_EXIT_SUCCESS, sProcess.iExitCode);
	AssertTrue(pcPort->TakeEvent(&eEvent, &sProcess));
	AssertInt(DPE_Ended, eEvent);
	AssertInt(0xFF, sProcess.uiProcess);
	AssertInt(sStatus.uiExitCode, sProcess.iExitCode);
	AssertFalse(pcPort->TakeEvent(&eEvent, &sProcess));
	AssertSize(0, pcPort->NumProcesses());

	//The drivers took the SD Card Board, both sound boards and the Coprocessor Board out of reset at boot (modplay.exe
	//left the first sound board disabled; nothing used the second), and the test the stray device (the kernal's reset
	//of it put its enable back).
	AssertInt((1 << TEST_HCP65_SD_SOCKET) | (1 << TEST_HCP65_AUDIO_SOCKET) | (1 << TEST_HCP65_AUDIO2_SOCKET) | (1 << TEST_HCP65_STRAY_SOCKET) | (1 << TEST_HCP65_BOOT_COPROC_SOCKET), cHCP65.GetDeviceEnables());
	AssertFalse(pcAudio->IsEnabled());
	AssertFalse(pcAudio2->IsEnabled());

	//boottest.exe loaded MULT and INVERT's upper half (round(2^32 / $8000) first) from the SD card to main memory at
	//$400000, and the kernal was copied from ROM banks 0-3 to MPU RAM.  The processes' pages of the remap table were
	//cleared when they exited.
	puiMain = cHCP65.MainMemoryAt(HCP65_TABLES_START) - HCP65_TABLES_START;  //Chip A: $400000 to $5FFFFF, the tables' banks.
	puiTables = (uint8*)malloc(HCP65_MATH_MULT_SIZE + HCP65_MATH_INVERT_SIZE);
	AssertTrue(TestKernalReadTables(puiTables));
	AssertTrue(memcmp(puiTables, &puiMain[HCP65_TABLES_START], HCP65_MATH_MULT_SIZE) == 0);
	AssertTrue(memcmp(&puiTables[HCP65_MATH_MULT_SIZE + HCP65_MATH_INVERT_OFFSET], &puiMain[HCP65_TABLES_START + HCP65_MATH_MULT_SIZE], HCP65_TABLES_END - HCP65_TABLES_START - HCP65_MATH_MULT_SIZE) == 0);
	free(puiTables);
	AssertInt(15, puiMain[HCP65_TABLES_START + ((3 << 8) | 5) * 2]);
	AssertInt(0x020000, puiMain[HCP65_TABLES_START + HCP65_MATH_MULT_SIZE] | (puiMain[HCP65_TABLES_START + HCP65_MATH_MULT_SIZE + 1] << 8) | (puiMain[HCP65_TABLES_START + HCP65_MATH_MULT_SIZE + 2] << 16));
	puiROM = psKernal->cOS.GetImageAt(0x10000);
	AssertTrue(memcmp(puiROM, &puiRAM[0x10000], 0x100) == 0);
	for (i = 0; i < 0x400; i++)
	{
		if (puiRAM[HCP65_REMAP_TABLE + 0xFC00 + i] != 0)
		{
			break;
		}
	}
	AssertInt(0x400, i);

	//What the sound board played: the song's first seconds as the host plays them, then silence until it was stopped.
	uiExpectedFrames = uiSeconds * MODPLAY_SAMPLE_RATE;
	acExpected.Init();
	TestKernalRenderSong(uiExpectedFrames, &acExpected);
	AssertInt(uiExpectedFrames * 2, (uint32)acExpected.NumElements());
	AssertTrue(acPlayed.NumElements() / 2 >= uiExpectedFrames);
	AssertTrue(acPlayed.NumElements() / 2 <= uiExpectedFrames + MODPLAY_BLOCK_FRAMES);
	if (acPlayed.NumElements() >= acExpected.NumElements())
	{
		puiPlayed = acPlayed.GetData();
		for (uiFirstDifference = 0; uiFirstDifference < acExpected.NumElements(); uiFirstDifference++)
		{
			if (puiPlayed[uiFirstDifference] != acExpected.GetData()[uiFirstDifference])
			{
				break;
			}
		}
		AssertInt((uint32)acExpected.NumElements(), uiFirstDifference);
		bSilence = true;
		for (i = (int)acExpected.NumElements(); i < (int)acPlayed.NumElements(); i++)
		{
			bSilence &= puiPlayed[i] == 0x80;
		}
		AssertTrue(bSilence);
	}
	AssertTrue(pcAudio->NumDroppedFrames() == 0);
	acExpected.Kill();
	acPlayed.Kill();

	//Booted again with a card whose modplay.exe has its code in the maths tables' banks: the kernal
	//refuses to load it (KERNAL_PROCESS_BAD_ADDRESS) and boottest.exe exits with 100 and why.  The card is a copy.
	acMisplaced.Init();
	AssertTrue(TestKernalMakeMisplacedExe(TEST_HCP65_MISPLACED_AT, &acMisplaced));
	AssertTrue(cFileUtil.Copy(TEST_HCP65_BOOT_CARD_IMAGE, TEST_HCP65_MISPLACED_CARD));
	AssertTrue(FatPutFileOnImage(TEST_HCP65_MISPLACED_CARD, "\\modplay.exe", acMisplaced.GetData(), acMisplaced.NumElements()));
	acMisplaced.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	AssertTrue(pcSDCard->InsertCard(TEST_HCP65_MISPLACED_CARD, false, TEST_HCP65_CARD_SOCKET));
	cHCP65.Reset();
	for (i = 0; i < TEST_HCP65_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_HCP65_RUN_CYCLES);
		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(100 + TEST_KERNAL_PROCESS_BAD_ADDRESS, sStatus.uiExitCode);
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cFileUtil.Delete(TEST_HCP65_MISPLACED_CARD);

	//The kernal stops without its seldom code (OS3.SYS) and says why: a card without it, then cards whose OS3.SYS isn't
	//an object, isn't a module (TestKernalMakeBadSeldom's cases), has no room in main memory, imports what the kernal
	//doesn't export, and has a field its value doesn't fit.
	for (i = 0; i < 6; i++)
	{
		AssertTrue(cFileUtil.Copy(TEST_HCP65_BLANK_SD_CARD, TEST_HCP65_NO_SELDOM_CARD));
		AssertTrue(FatPutDiskFileOnImage(TEST_HCP65_NO_SELDOM_CARD, HCP65_OS_PATH, TEST_HCP65_OS_FILE));
		AssertTrue(FatPutDiskFileOnImage(TEST_HCP65_NO_SELDOM_CARD, HCP65_LATE_PATH, TEST_HCP65_LATE_FILE));
		if (i == 1)
		{
			memset(auiFrames, 0xAA, 64);
			AssertTrue(FatPutFileOnImage(TEST_HCP65_NO_SELDOM_CARD, HCP65_SELDOM_PATH, auiFrames, 64));
		}
		else if (i >= 2)
		{
			acMisplaced.Init();
			AssertTrue(TestKernalMakeBadSeldom(i - 2, &acMisplaced));
			AssertTrue(FatPutFileOnImage(TEST_HCP65_NO_SELDOM_CARD, HCP65_SELDOM_PATH, acMisplaced.GetData(), acMisplaced.NumElements()));
			acMisplaced.Kill();
		}
		AssertTrue(pcSDCard->InsertCard(TEST_HCP65_NO_SELDOM_CARD, false, TEST_HCP65_CARD_SOCKET));
		cHCP65.Reset();
		sStatus.uiState = 0;
		for (uiFrames = 0; uiFrames < TEST_HCP65_MAX_RUNS; uiFrames++)
		{
			cHCP65.Run(TEST_HCP65_RUN_CYCLES);
			TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
			if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
			{
				break;
			}
		}
		AssertInt(TEST_KERNAL_STATE_NO_SELDOM, sStatus.uiState);
		AssertInt(aiNoSeldom[i], sStatus.uiBootResult);
		pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
		cFileUtil.Delete(TEST_HCP65_NO_SELDOM_CARD);
	}

	//modplay.exe is debugged on this card (BootCard.hcp65card): there boottest.exe's argument is zero, so it plays
	//the whole song.
	TestKernalSetStartUp(TEST_HCP65_BOOT_CARD_IMAGE, TEST_HCP65_BOOT_PROGRAM_PATH, 0, &uiStatus);

	cHCP65.Kill();
	cMainboard.Kill();

	TestKernalBootVectors(psKernal);
}


//////////////////////////////////////////////////////////////////////////
//
// uiWidth columns of pSource from uiLeft (all its rows), each pixel
// TEST_HCP65_SPRITES_SCALE times as big, and left to right the other way
// if bMirror.
//
//////////////////////////////////////////////////////////////////////////
static Ptr<CImage> TestSpritesScale(Ptr<CImage> pSource, uint32 uiLeft, uint32 uiWidth, bool bMirror)
{
	Ptr<CImage>	pDest;
	uint8*		puiSource;
	uint8*		puiDest;
	lsize		uiPixel;
	uint32		uiSourceWidth;
	uint32		uiHeight;
	uint32		uiDestWidth;
	uint32		uiColumn;
	uint32		x;
	uint32		y;

	uiSourceWidth = pSource->GetWidth();
	uiHeight = pSource->GetHeight();
	uiDestWidth = uiWidth * TEST_HCP65_SPRITES_SCALE;
	pDest = OPMalloc<CImage>(uiDestWidth, uiHeight * TEST_HCP65_SPRITES_SCALE, pSource);
	uiPixel = pSource->GetByteSize() / ((lsize)uiSourceWidth * uiHeight);
	if (pDest->GetByteSize() != uiPixel * uiDestWidth * uiHeight * TEST_HCP65_SPRITES_SCALE)
	{
		return NULL;
	}
	puiSource = (uint8*)pSource->GetData();
	puiDest = (uint8*)pDest->GetData();
	for (y = 0; y < uiHeight * TEST_HCP65_SPRITES_SCALE; y++)
	{
		for (x = 0; x < uiDestWidth; x++)
		{
			uiColumn = x / TEST_HCP65_SPRITES_SCALE;
			if (bMirror)
			{
				uiColumn = uiWidth - 1 - uiColumn;
			}
			memcpy(&puiDest[(y * uiDestWidth + x) * uiPixel], &puiSource[((y / TEST_HCP65_SPRITES_SCALE) * uiSourceWidth + uiLeft + uiColumn) * uiPixel], uiPixel);
		}
	}
	return pDest;
}


//////////////////////////////////////////////////////////////////////////
//
// sprites' images, with SupportLib's SFT writer (the pixels R3G3B2, the
// colours SFTColours shows): Output/STAGE.SFT, the stage (an opaque
// 640 by 400), and Output/MAKI.SFT, Maki's frames in a container,
// transparent and 84 by 182 each: standing then six walking, facing
// right, then the same facing left; and Output/FLOWER.SFT, the flower at
// the stage's bottom right that is drawn in front of her (80 by 94, the stem and leaves under it too).
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalMakeSprites(void)
{
	CArrayImage		acFrames;
	CSFTQuantised	cQuantised;
	Ptr<CImage>		pStand;
	Ptr<CImage>		pWalk;
	Ptr<CImage>		pStage;
	Ptr<CImage>		pFlower;
	uint32			uiFrameWidth;
	uint32			i;
	bool			bResult;
	bool			bMirror;
	int				iSide;

	DataIOInit();
	ObjectsInit();
	pStage = ReadImage(LT_Persistent, (char*)TEST_HCP65_STAGE_IMAGE);
	pStand = ReadImage(LT_Persistent, (char*)TEST_HCP65_MAKI_STAND_IMAGE);
	pWalk = ReadImage(LT_Persistent, (char*)TEST_HCP65_MAKI_WALK_IMAGE);
	pFlower = ReadImage(LT_Persistent, (char*)TEST_HCP65_FLOWER_IMAGE);
	bResult = pStage.IsNotNull() && pStand.IsNotNull() && pWalk.IsNotNull() && pFlower.IsNotNull();
	if (bResult)
	{
		pStage = TestSpritesScale(pStage, 0, pStage->GetWidth(), false);
		bResult = pStage.IsNotNull() && SaveSFT(pStage, (char*)TEST_HCP65_STAGE_FILE);
	}
	if (bResult)
	{
		pFlower = TestSpritesScale(pFlower, 0, pFlower->GetWidth(), false);
		bResult = pFlower.IsNotNull() && SaveSFT(pFlower, (char*)TEST_HCP65_FLOWER_FILE, true);
	}
	if (bResult)
	{
		acFrames.Init();
		uiFrameWidth = pWalk->GetWidth() / TEST_HCP65_MAKI_WALK_FRAMES;
		for (iSide = 0; iSide < 2; iSide++)
		{
			bMirror = iSide == 1;
			acFrames.Add(TestSpritesScale(pStand, 0, pStand->GetWidth(), bMirror));
			for (i = 0; i < TEST_HCP65_MAKI_WALK_FRAMES; i++)
			{
				acFrames.Add(TestSpritesScale(pWalk, i * uiFrameWidth, uiFrameWidth, bMirror));
			}
		}
		bResult = QuantiseSFT(&acFrames, 255, &cQuantised);
		if (bResult)
		{
			bResult = SaveSFTQuantised(&cQuantised, (char*)TEST_HCP65_MAKI_FILE);
			cQuantised.Kill();
		}
		acFrames.Kill();
	}
	pStage = NULL;
	pStand = NULL;
	pWalk = NULL;
	pFlower = NULL;
	ObjectsKill(false);
	DataIOKill();
	AssertTrue(bResult);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Copies the blank SD card image to Output/SDCard.img, the system card
// the emulator boots: \OS\INIT.EXE (HCP65/Init) and \OS\SHELL.EXE
// (HCP65/Shell), the programs, the drivers, the console's font, sprites'
// images (TestKernalMakeSprites), the maths tables and \HELLO.TXT.  It has no
// \OS\STARTUP.TXT: the kernal runs INIT.EXE.
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalPutSystemFiles(void)
{
	bool	bResult;

	bResult = TestKernalCopyBlankCard(TEST_HCP65_SYSTEM_CARD_IMAGE);
	bResult = bResult && TestKernalPutExe(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_INIT_PATH, TEST_HCP65_INIT_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false);
	bResult = bResult && TestKernalPutExe(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_SHELL_PATH, TEST_HCP65_SHELL_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false);
	bResult = bResult && TestKernalPutExe(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_SPRITES_PATH, TEST_HCP65_SPRITES_PROGRAM, NULL, TEST_HCP65_SPRITES_HEAP, false);
	bResult = bResult && TestKernalPutExe(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_LCD_PROGRAM_PATH, TEST_HCP65_LCD_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false);
	bResult = bResult && TestKernalPutExe(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_PRINT_PATH, TEST_HCP65_PRINT_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false);
	bResult = bResult && TestKernalPutDriver(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER);
	bResult = bResult && TestKernalPutDriver(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_PS2_DRIVER_PATH, TEST_HCP65_PS2_DRIVER);
	bResult = bResult && TestKernalPutDriver(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER);
	bResult = bResult && TestKernalPutDriver(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_BLITTER_DRIVER_PATH, TEST_HCP65_BLITTER_DRIVER);
	bResult = bResult && TestKernalPutDriver(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_GRAPHICS_DRIVER_PATH, TEST_HCP65_GRAPHICS_DRIVER);
	bResult = bResult && TestKernalPutDriver(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_LCD_DRIVER_PATH, TEST_HCP65_LCD_DRIVER);
	bResult = bResult && TestKernalPutDriver(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_SOUND_DRIVER_PATH, TEST_HCP65_SOUND_DRIVER);
	bResult = bResult && TestKernalPutTables(TEST_HCP65_SYSTEM_CARD_IMAGE);
	bResult = bResult && FatPutDiskFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_FONT_PATH, TEST_HCP65_FONT);
	bResult = bResult && TestKernalMakeSprites();
	bResult = bResult && FatPutDiskFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_STAGE_PATH, TEST_HCP65_STAGE_FILE);
	bResult = bResult && FatPutDiskFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_MAKI_PATH, TEST_HCP65_MAKI_FILE);
	bResult = bResult && FatPutDiskFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_FLOWER_PATH, TEST_HCP65_FLOWER_FILE);
	bResult = bResult && FatPutFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_HELLO_PATH, (uint8*)TEST_HCP65_HELLO_TEXT, strlen(TEST_HCP65_HELLO_TEXT));
	AssertTrue(bResult);
	return bResult;
}


//The shell's machine and the terminal on the UART Board's TTL port, the console's.
struct STestShell
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65UARTBoard*	pcUART;
	CHCP65Terminal		cTerminal;
	uint32				uiStatus;
	int					iRuns;		//How many runs of TEST_UART_RUN_CYCLES the last command took.
};


//////////////////////////////////////////////////////////////////////////
//
// Runs the machine until the terminal's last line is a prompt (the current
// directory, then TEST_HCP65_SHELL_PROMPT), the cursor after it, and puts what it shows in *pszText.  False if it
// doesn't in iMaxRuns runs of TEST_UART_RUN_CYCLES.
//
//////////////////////////////////////////////////////////////////////////
static bool TestShellRunToPrompt(STestShell* psShell, CChars* pszText, int iMaxRuns = TEST_HCP65_SHELL_MAX_RUNS)
{
	STestKernalStatus	sStatus;
	size				uiLast;
	char*				szLine;
	size				uiLength;
	int					i;

	for (i = 0; i < iMaxRuns; i++)
	{
		psShell->cHCP65.Run(TEST_UART_RUN_CYCLES);
		psShell->cTerminal.Update();
		uiLast = psShell->cTerminal.NumLines() - 1;
		szLine = psShell->cTerminal.GetLine(uiLast);
		uiLength = strlen(szLine);
		if ((szLine[0] == '/') && (uiLength >= 4) && (strcmp(&szLine[uiLength - 3], TEST_HCP65_SHELL_PROMPT) == 0) && (psShell->cTerminal.GetColumn() == uiLength) &&
			(psShell->pcUART->GetTTL()->NumHostToSend() == 0))
		{
			pszText->Kill();
			pszText->Init();
			psShell->cTerminal.GetText(pszText);
			psShell->iRuns = i + 1;
			return true;
		}
		TestKernalReadStatus(psShell->cHCP65.GetMPURAM(), psShell->uiStatus, &sStatus);
		if (TestKernalIsDone(&sStatus) || psShell->cHCP65.IsStopped())
		{
			break;
		}
	}
	if (getenv("TEST_HCP65_VERBOSE"))
	{
		pszText->Kill();
		pszText->Init();
		psShell->cTerminal.GetText(pszText);
		printf("No prompt: state %d, stopped %d, PC $%06X, process $%02X, depth %d, terminal:\n%s\n", sStatus.uiState, psShell->cHCP65.IsStopped(), psShell->cHCP65.GetMPU()->GetProgramAddress(), psShell->cHCP65.GetProcessID(), psShell->cHCP65.GetInterruptDepth(), pszText->Text());
		fflush(stdout);
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Types szCommand and Enter at the terminal, and runs until the shell
// prompts again, for up to iMaxRuns runs of TEST_UART_RUN_CYCLES (how many
// it took in psShell->iRuns).  *pszOutput is what it showed from the
// command's line on.
//
//////////////////////////////////////////////////////////////////////////
static bool TestShellCommand(STestShell* psShell, const char* szCommand, CChars* pszOutput, int iMaxRuns = TEST_HCP65_SHELL_MAX_RUNS)
{
	CChars	szText;
	CChars	szLine;
	bool	bPrompted;
	size	uiCommand;

	psShell->cTerminal.Clear();
	psShell->pcUART->GetTTL()->HostSend((const uint8*)szCommand, strlen(szCommand));
	psShell->pcUART->GetTTL()->HostSend((const uint8*)"\r", 1);
	szText.Init();
	bPrompted = TestShellRunToPrompt(psShell, &szText, iMaxRuns);
	AssertTrue(bPrompted);

	//What follows the command as it was echoed.
	szLine.Init(szCommand);
	uiCommand = szText.Find(0, szLine.Text());
	pszOutput->Kill();
	pszOutput->Init((uiCommand != ARRAY_ELEMENT_NOT_FOUND) ? szText.Text(uiCommand + szLine.Length()) : szText.Text());
	szLine.Kill();
	szText.Kill();
	if (getenv("TEST_HCP65_VERBOSE"))
	{
		printf("%s:\n%s\n", szCommand, pszOutput->Text());
		fflush(stdout);
	}
	return bPrompted;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether szText has szPart in it.
//
//////////////////////////////////////////////////////////////////////////
static bool TestShellHas(CChars* pszText, const char* szPart)
{
	return strstr(pszText->Text(), szPart) != NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Files a program started with & has open for writing (print.exe 18), one
// with a line on the card and one with nothing on it yet: the shell says
// each is in use, whatever it is asked to do with it, and does nothing to
// it.  The program ended, they can be used.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalShellInUse(STestShell* psShell, CChars* pszOutput)
{
	const char*	pc;
	char		szKill[16];
	uint16		i;

	AssertTrue(TestShellCommand(psShell, "/print.exe 18 held.txt empty.txt &", pszOutput));
	pc = strchr(pszOutput->Text(), '[');
	AssertNotNull(pc);
	sprintf(szKill, "kill %u", pc ? (unsigned int)atoi(pc + 1) : 0);

	//held.txt is the second it opens.
	for (i = 0; i < TEST_HCP65_SHELL_KILL_TRIES; i++)
	{
		AssertTrue(TestShellCommand(psShell, "cat held.txt", pszOutput));
		if (!TestShellHas(pszOutput, "isn't there"))
		{
			break;
		}
	}
	AssertTrue(TestShellHas(pszOutput, "\n/held.txt is in use.\n"));
	AssertTrue(TestShellCommand(psShell, "cat empty.txt", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n/empty.txt is in use.\n"));
	AssertTrue(TestShellCommand(psShell, "cp held.txt copy.txt", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n/held.txt is in use.\n"));
	AssertTrue(TestShellCommand(psShell, "cp empty.txt copy.txt", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n/empty.txt is in use.\n"));
	AssertTrue(TestShellCommand(psShell, "cat copy.txt", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "/copy.txt isn't there."));
	AssertTrue(TestShellCommand(psShell, "cp hello.txt held.txt", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n/held.txt is in use.\n"));
	AssertTrue(TestShellCommand(psShell, "rm held.txt", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n/held.txt is in use.\n"));
	AssertTrue(TestShellCommand(psShell, "/held.txt", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n/held.txt is in use.\n"));
	AssertTrue(TestShellCommand(psShell, "/held.txt &", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n/held.txt is in use.\n"));

	//Its files are closed as it ends.
	AssertTrue(TestShellCommand(psShell, szKill, pszOutput));
	for (i = 0; i < TEST_HCP65_SHELL_KILL_TRIES; i++)
	{
		AssertTrue(TestShellCommand(psShell, "jobs", pszOutput));
		if (!TestShellHas(pszOutput, "running"))
		{
			break;
		}
	}
	AssertTrue(TestShellHas(pszOutput, " done"));
	AssertTrue(TestShellCommand(psShell, "cat held.txt", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\nHeld\n"));
	AssertTrue(TestShellCommand(psShell, "cat empty.txt", pszOutput));
	AssertFalse(TestShellHas(pszOutput, "/empty.txt"));
	AssertTrue(TestShellCommand(psShell, "cp empty.txt copy.txt", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n0 bytes copied.\n"));
	AssertTrue(TestShellCommand(psShell, "rm copy.txt", pszOutput));
	AssertTrue(TestShellCommand(psShell, "rm empty.txt", pszOutput));
	AssertTrue(TestShellCommand(psShell, "rm held.txt", pszOutput));
	AssertFalse(TestShellHas(pszOutput, "/held.txt"));
}


//////////////////////////////////////////////////////////////////////////
//
// Boots the system card (Output/SDCard.img) at the real board's 20MHz with
// the SD Card Board, the UART Board and a Memory Board, and uses the shell
// through the console, a terminal on the UART Board's TTL port.  The
// kernal runs \OS\INIT.EXE (there is no STARTUP.TXT), which loads the
// maths tables and runs the shell; the shell lists directories, shows,
// copies and deletes files, makes a directory, says what the boards and
// drivers are, what the memory is and how big the console is, refuses
// what isn't a command or a program, runs print.exe with the rest of its
// line as its arguments, says which files are in use
// (TestKernalShellInUse), and runs a program (itself).  "exit"
// ends it, and INIT.EXE starts it again.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalShell(STestKernal* psKernal)
{
	STestShell			sShell;
	STestKernalStatus	sStatus;
	CHCP65SDCard*		pcSDCard;
	CChars				szOutput;
	char				szJob[64];
	const char*			pc;
	uint16				uiJob;
	uint16				i;

	if (!TestKernalPutSystemFiles())
	{
		return;
	}
	sShell.uiStatus = TEST_KERNAL_STATUS_ADDRESS;

	sShell.cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&sShell.cMainboard, &sShell.cHCP65, TEST_HCP65_SHELL_MACHINE))
	{
		sShell.cHCP65.Kill();
		sShell.cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&sShell.cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&sShell.cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	sShell.pcUART = (CHCP65UARTBoard*)TestKernalBoard(&sShell.cMainboard, TEST_HCP65_UART_SOCKET, HCP65_UART_NAME);
	sShell.cTerminal.Init();
	sShell.cTerminal.Attach(sShell.pcUART->GetTTL());
	TestKernalStart(&sShell.cHCP65, psKernal);

	//INIT.EXE ran the shell, which said what it is and prompted.
	szOutput.Init();
	AssertTrue(TestShellRunToPrompt(&sShell, &szOutput));
	AssertTrue(TestShellHas(&szOutput, TEST_HCP65_SHELL_BANNER));
	TestKernalReadStatus(sShell.cHCP65.GetMPURAM(), sShell.uiStatus, &sStatus);
	AssertInt(TEST_KERNAL_STATE_MOUNTED, sStatus.uiState);
	AssertInt(0, sStatus.uiDriverError);
	AssertInt(1 << TEST_HCP65_UART_SOCKET, sStatus.uiLoadedDrivers);

	AssertTrue(TestShellCommand(&sShell, "ls", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "  OS/\n"));
	AssertTrue(TestShellHas(&szOutput, "24  HELLO.TXT"));
	AssertTrue(TestShellCommand(&sShell, "cat hello.txt", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nHello from the SD card.\n"));
	AssertTrue(TestShellCommand(&sShell, "cp hello.txt copy.txt", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "24 bytes copied."));
	AssertTrue(TestShellCommand(&sShell, "cat copy.txt", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nHello from the SD card.\n"));
	AssertTrue(TestShellCommand(&sShell, "rm copy.txt", &szOutput));
	AssertTrue(TestShellCommand(&sShell, "cat copy.txt", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "/copy.txt isn't there."));
	AssertTrue(TestShellCommand(&sShell, "mkdir work", &szOutput));
	AssertTrue(TestShellCommand(&sShell, "cd work", &szOutput));
	AssertTrue(TestShellCommand(&sShell, "pwd", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/work\n"));
	AssertTrue(TestShellCommand(&sShell, "cd ../os", &szOutput));
	AssertTrue(TestShellCommand(&sShell, "ls", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "SHELL.EXE"));
	AssertTrue(TestShellHas(&szOutput, "  Drivers/\n") || TestShellHas(&szOutput, "  DRIVERS/\n"));
	AssertTrue(TestShellCommand(&sShell, "cd", &szOutput));
	AssertTrue(TestShellCommand(&sShell, "pwd", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/\n"));
	AssertTrue(TestShellCommand(&sShell, "lsdev", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "SD Card Board"));
	AssertTrue(TestShellHas(&szOutput, "built in"));
	AssertTrue(TestShellHas(&szOutput, "UART Board            UART.DRV"));
	AssertTrue(TestShellCommand(&sShell, "lsmod", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "UART.DRV      UART Board"));
	AssertTrue(TestShellCommand(&sShell, "free", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "Main memory        4096KB (64 banks)"));
	AssertTrue(TestShellCommand(&sShell, "mode", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "80 columns, 24 rows"));
	AssertTrue(TestShellCommand(&sShell, "nosuch", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "nosuch isn't a command or a program."));
	AssertTrue(TestShellCommand(&sShell, "help", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "lsdev    The boards in the device sockets"));

	//Jobs (A7, C12): the shell lists the programs it started with &, which may be on any processor, from its own list.
	//A second shell started in the background runs; ended, it is shown once as done, then forgotten.
	AssertTrue(TestShellCommand(&sShell, "shell &", &szOutput));
	pc = strchr(szOutput.Text(), '[');
	AssertNotNull(pc);
	uiJob = pc ? (uint16)atoi(pc + 1) : 0;
	AssertTrue(uiJob != 0);
	sprintf(szJob, "[%u] /OS/shell.EXE running\n", (unsigned int)uiJob);
	AssertTrue(TestShellCommand(&sShell, "jobs", &szOutput));
	AssertTrue(TestShellHas(&szOutput, szJob));
	sprintf(szJob, "kill %u", (unsigned int)uiJob);
	AssertTrue(TestShellCommand(&sShell, szJob, &szOutput));
	AssertFalse(TestShellHas(&szOutput, "No job"));
	//The job ends as it next leaves the kernal, once it has the UART's gate, which the first shell's wait for a key
	//lets go each second: it comes before the first shell's next wait (KernalTakeGates).
	sprintf(szJob, "[%u] /OS/shell.EXE done, exit code 65534\n", (unsigned int)uiJob);
	for (i = 0; i < TEST_HCP65_SHELL_KILL_TRIES; i++)
	{
		AssertTrue(TestShellCommand(&sShell, "jobs", &szOutput));
		if (!TestShellHas(&szOutput, "running"))
		{
			break;
		}
	}
	AssertTrue(TestShellHas(&szOutput, szJob));
	AssertTrue(TestShellCommand(&sShell, "jobs", &szOutput));
	AssertFalse(TestShellHas(&szOutput, "shell.EXE"));

	//A program's arguments are the rest of its line, as typed: print.exe's argument 15 prints them.
	AssertTrue(TestShellCommand(&sShell, "/print.exe 15 a \"b  c\"", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "4 [" TEST_HCP65_PRINT_PATH "] [15] [a] [b  c]\n"));

	TestKernalShellInUse(&sShell, &szOutput);

	//A program run from the shell: the shell itself, found in \OS, whose exit comes back here.
	AssertTrue(TestShellCommand(&sShell, "shell", &szOutput));
	AssertTrue(TestShellHas(&szOutput, TEST_HCP65_SHELL_BANNER));
	AssertTrue(TestShellCommand(&sShell, "exit", &szOutput));
	AssertFalse(TestShellHas(&szOutput, TEST_HCP65_SHELL_BANNER));

	//The first shell's exit: INIT.EXE starts it again.
	AssertTrue(TestShellCommand(&sShell, "exit", &szOutput));
	AssertTrue(TestShellHas(&szOutput, TEST_HCP65_SHELL_BANNER));

	AssertFalse(sShell.cHCP65.IsStopped());
	AssertTrue(pcSDCard->NumSectorsWritten() > 0);
	szOutput.Kill();
	sShell.cTerminal.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	sShell.cHCP65.Kill();
	sShell.cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Boots szMachine (the shell's: the system card, and the UART Board's
// TTL port as the console) and runs to the shell's prompt; false if it
// couldn't.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalStartShellOn(STestKernal* psKernal, STestShell* psShell, const char* szMachine, CChars* pszOutput)
{
	psShell->uiStatus = TEST_KERNAL_STATUS_ADDRESS;
	psShell->cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&psShell->cMainboard, &psShell->cHCP65, szMachine))
	{
		psShell->cHCP65.Kill();
		psShell->cMainboard.Kill();
		return false;
	}
	psShell->pcUART = (CHCP65UARTBoard*)TestKernalBoard(&psShell->cMainboard, TEST_HCP65_UART_SOCKET, HCP65_UART_NAME);
	psShell->cTerminal.Init();
	psShell->cTerminal.Attach(psShell->pcUART->GetTTL());
	TestKernalStart(&psShell->cHCP65, psKernal);
	AssertTrue(TestShellRunToPrompt(psShell, pszOutput));
	AssertTrue(TestShellHas(pszOutput, TEST_HCP65_SHELL_BANNER));
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalStopShellOn(STestShell* psShell)
{
	CHCP65SDCard*	pcSDCard;

	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&psShell->cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	psShell->cTerminal.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	psShell->cHCP65.Kill();
	psShell->cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// date -zone szZone, which the shell takes if bTaken (else it says what a
// zone is), then date -zone, which must show szShown.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalClockZone(STestShell* psShell, const char* szZone, bool bTaken, const char* szShown, CChars* pszOutput)
{
	CChars	szCommand;

	szCommand.Init("date -zone ");
	szCommand.Append(szZone);
	AssertTrue(TestShellCommand(psShell, szCommand.Text(), pszOutput));
	szCommand.Kill();
	AssertBool(!bTaken, TestShellHas(pszOutput, "date: the zone is the minutes ahead of UTC, -720 to +840."));
	AssertTrue(TestShellCommand(psShell, "date -zone", pszOutput));
	AssertTrue(TestShellHas(pszOutput, szShown));
}


//////////////////////////////////////////////////////////////////////////
//
// The shell's card, saved to Output, has szName with its date (create, or
// with bModified modify) uiDate and its time's hour and minute uiHourMinute
// (FAT's: the hour above six bits of minutes), as the kernal dated it.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalClockDated(STestShell* psShell, const char* szName, bool bModified, uint16 uiDate, uint16 uiHourMinute)
{
	CHCP65SDCard*		pcSDCard;
	SFatDirectoryEntry	sEntry;
	uint16				uiEntryDate;
	uint16				uiEntryTime;

	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&psShell->cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	AssertTrue(pcSDCard->SaveCard(TEST_HCP65_CLOCK_DATED_IMAGE, TEST_HCP65_CARD_SOCKET));
	AssertTrue(FatGetEntryFromImage(TEST_HCP65_CLOCK_DATED_IMAGE, szName, &sEntry));
	uiEntryDate = bModified ? sEntry.sRaw.uEntry.sFatRawCommon.uiModifyDate : sEntry.sRaw.uEntry.sFatRawCommon.uiCreateDate;
	uiEntryTime = bModified ? sEntry.sRaw.uEntry.sFatRawCommon.uiModifyTime : sEntry.sRaw.uEntry.sFatRawCommon.uiCreateTime;
	AssertIntHex(uiDate, uiEntryDate);
	AssertIntHex(uiHourMinute, uiEntryTime >> 5);
}


//////////////////////////////////////////////////////////////////////////
//
// The real time clock, through the shell's date: Clock.xml's clock starts
// ten seconds before midnight UTC on 30 June 2026, and the card keeps a
// zone of -300 (\OS\CLOCK.TXT), which the shell gives the kernal as it
// starts.  date shows the local time, date -zone changes the zone and keeps
// it, and date sets the clock, which the emulated chip then holds in UTC;
// what the kernal writes then is dated by it, in local time.
// ClockFlat.xml's battery is flat: the clock isn't set until date sets it,
// and what is written before is dated 1980-01-01 00:00, FAT's first date,
// whatever the zone (+120 there).  ClockNone.xml has no clock: date says
// the clock isn't set and can't be, and its CLOCK.TXT isn't a number, so
// the zone is 0.  A program's time() agrees with the shell's date
// (print.exe 16), and the zone can be any minute from -720 to +840.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalClock(STestKernal* psKernal)
{
	STestShell			sShell;
	STestKernalStatus	sStatus;
	CChars				szOutput;
	int64				iTime;

	if (!TestKernalPutSystemFiles() ||
		!FatPutFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, "\\OS\\CLOCK.TXT", (uint8*)"-300\n", 5))
	{
		AssertTrue(false);
		return;
	}
	szOutput.Init();
	if (!TestKernalStartShellOn(psKernal, &sShell, TEST_HCP65_CLOCK_MACHINE, &szOutput))
	{
		szOutput.Kill();
		return;
	}
	TestKernalReadStatus(sShell.cHCP65.GetMPURAM(), sShell.uiStatus, &sStatus);
	AssertInt(TEST_KERNAL_CLOCK_SET, sStatus.uiClock);
	AssertLong(HCP65_DEFAULT_CLOCK_RATE, sStatus.uiClockRate);

	//The zone from the card: 18:59 or 19:00 on the 30th, local.
	AssertTrue(TestShellCommand(&sShell, "date -zone", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nUTC-05:00\n"));
	AssertTrue(TestShellCommand(&sShell, "date", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nTuesday 30 June 2026 "));
	AssertTrue(TestShellHas(&szOutput, " UTC-05:00\n"));

	//Two hours ahead it is the 1st of July, and the zone is kept on the card.
	AssertTrue(TestShellCommand(&sShell, "date -zone +120", &szOutput));
	AssertFalse(TestShellHas(&szOutput, "date:"));
	AssertTrue(TestShellCommand(&sShell, "cat /os/clock.txt", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n+120\n"));
	AssertTrue(TestShellCommand(&sShell, "date", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nWednesday 1 July 2026 0"));
	AssertTrue(TestShellHas(&szOutput, " UTC+02:00\n"));

	//Setting it: the time typed is local, the chip holds UTC, two hours behind.
	AssertTrue(TestShellCommand(&sShell, "date 2026-12-11 14:35:02", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nFriday 11 December 2026 14:35:0"));
	iTime = sShell.cMainboard.GetClockDevice()->GetTime();
	AssertTrue((iTime >= 1796992502LL) && (iTime < 1796992502LL + 10));
	AssertTrue(sShell.cMainboard.GetClockDevice()->IsRunning());

	//A program's own time() and localtime agree with the shell's: print.exe 16 ends with 16.
	AssertTrue(TestShellCommand(&sShell, "/print.exe 16 2026-12-11 14:35", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n2026-12-11 14:35\n") || TestShellHas(&szOutput, "\n2026-12-11 14:36\n"));
	AssertTrue(TestShellHas(&szOutput, "Exit code 16"));

	//A file copied and a directory made are dated 2026-12-11 14:35, local.
	AssertTrue(TestShellCommand(&sShell, "cp /os/clock.txt /dated.txt", &szOutput));
	AssertFalse(TestShellHas(&szOutput, "cp:"));
	AssertTrue(TestShellCommand(&sShell, "mkdir /dated", &szOutput));
	AssertFalse(TestShellHas(&szOutput, "mkdir:"));
	TestKernalClockDated(&sShell, "\\DATED.TXT", false, TEST_HCP65_CLOCK_DATE, TEST_HCP65_CLOCK_HOUR_MINUTE);
	TestKernalClockDated(&sShell, "\\DATED.TXT", true, TEST_HCP65_CLOCK_DATE, TEST_HCP65_CLOCK_HOUR_MINUTE);
	TestKernalClockDated(&sShell, "\\DATED", false, TEST_HCP65_CLOCK_DATE, TEST_HCP65_CLOCK_HOUR_MINUTE);

	//F2: ls -l shows when each was written (CLOCK.TXT is "+120\n", 5 bytes); ls alone doesn't.
	AssertTrue(TestShellCommand(&sShell, "ls -l /", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n2026-12-11 14:35           5  dated.txt\n"));
	AssertTrue(TestShellHas(&szOutput, "\n2026-12-11 14:35              dated/\n"));
	AssertTrue(TestShellCommand(&sShell, "ls /", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n         5  dated.txt\n"));
	AssertFalse(TestShellHas(&szOutput, "2026-12-11"));

	//What isn't a time or a zone.
	AssertTrue(TestShellCommand(&sShell, "date -zone 900", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "date: the zone is the minutes ahead of UTC, -720 to +840."));
	AssertTrue(TestShellCommand(&sShell, "date 1999-12-31 23:59:59", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "date: the clock keeps 2000 to 2199."));
	AssertTrue(TestShellCommand(&sShell, "date 2026-13-01 00:00:00", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "Use: date [YYYY-MM-DD hh:mm:ss] or date -zone [minutes]"));
	AssertTrue(TestShellCommand(&sShell, "date 2026-02-29 12:00:00", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "date: the month hasn't that day."));
	AssertTrue(TestShellCommand(&sShell, "date 2028-02-29 12:00:00", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nTuesday 29 February 2028 12:00:0"));
	AssertTrue(TestShellCommand(&sShell, "date -zone", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nUTC+02:00\n"));

	//Zones not whole hours, the limits, and what isn't a zone.
	TestKernalClockZone(&sShell, "+345", true, "\nUTC+05:45\n", &szOutput);
	TestKernalClockZone(&sShell, "-330", true, "\nUTC-05:30\n", &szOutput);
	TestKernalClockZone(&sShell, "-720", true, "\nUTC-12:00\n", &szOutput);
	TestKernalClockZone(&sShell, "+840", true, "\nUTC+14:00\n", &szOutput);
	TestKernalClockZone(&sShell, "-721", false, "\nUTC+14:00\n", &szOutput);
	TestKernalClockZone(&sShell, "+841", false, "\nUTC+14:00\n", &szOutput);
	TestKernalClockZone(&sShell, "abc", false, "\nUTC+14:00\n", &szOutput);
	TestKernalStopShellOn(&sShell);

	//A flat battery: the kernal finds the clock but it isn't set until date sets it.
	if (!TestKernalPutSystemFiles() ||
		!FatPutFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, "\\OS\\CLOCK.TXT", (uint8*)"+120\n", 5) ||
		!TestKernalStartShellOn(psKernal, &sShell, TEST_HCP65_CLOCK_FLAT_MACHINE, &szOutput))
	{
		szOutput.Kill();
		return;
	}
	TestKernalReadStatus(sShell.cHCP65.GetMPURAM(), sShell.uiStatus, &sStatus);
	AssertInt(TEST_KERNAL_CLOCK_NOT_SET, sStatus.uiClock);
	AssertFalse(sShell.cMainboard.GetClockDevice()->IsRunning());
	AssertTrue(TestShellCommand(&sShell, "date", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nThe clock is not set.\n"));
	AssertTrue(TestShellCommand(&sShell, "mkdir /undated", &szOutput));
	TestKernalClockDated(&sShell, "\\UNDATED", false, TEST_HCP65_CLOCK_FLOOR_DATE, 0);
	AssertTrue(TestShellCommand(&sShell, "ls -l /", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n1980-01-01 00:00              undated/\n"));
	AssertTrue(TestShellCommand(&sShell, "date 2026-12-11 14:35:02", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nFriday 11 December 2026 14:35:0"));
	AssertTrue(TestShellHas(&szOutput, " UTC+02:00\n"));
	AssertTrue(sShell.cMainboard.GetClockDevice()->IsRunning());
	TestKernalReadStatus(sShell.cHCP65.GetMPURAM(), sShell.uiStatus, &sStatus);
	AssertInt(TEST_KERNAL_CLOCK_SET, sStatus.uiClock);
	TestKernalStopShellOn(&sShell);

	//No clock, and a CLOCK.TXT that isn't a number: the shell's zone is 0.
	if (!TestKernalPutSystemFiles() ||
		!FatPutFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, "\\OS\\CLOCK.TXT", (uint8*)"abc\n", 4) ||
		!TestKernalStartShellOn(psKernal, &sShell, TEST_HCP65_CLOCK_NONE_MACHINE, &szOutput))
	{
		szOutput.Kill();
		return;
	}
	TestKernalReadStatus(sShell.cHCP65.GetMPURAM(), sShell.uiStatus, &sStatus);
	AssertInt(TEST_KERNAL_CLOCK_NONE, sStatus.uiClock);

	//ClockNone.xml's ClockRate is 12.5MHz: the kernal measured it, and a program asks for it (print.exe 17).
	AssertLong(12500000, (int64)sShell.cHCP65.GetClockRate());
	AssertLong(12500000, sStatus.uiClockRate);
	AssertTrue(TestShellCommand(&sShell, "/print.exe 17", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nClock rate 12500000\n"));
	AssertTrue(TestShellHas(&szOutput, "Exit code 17"));
	AssertTrue(TestShellCommand(&sShell, "date -zone", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nUTC+00:00\n"));
	AssertTrue(TestShellCommand(&sShell, "date", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nThe clock is not set.\n"));
	AssertTrue(TestShellCommand(&sShell, "date 2026-12-11 14:35:02", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\ndate: the machine has no clock.\n"));
	TestKernalStopShellOn(&sShell);
	szOutput.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A card with a volume, the blank card image, with szName holding szText.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalMakeDataCard(const char* szImage, const char* szName, const char* szText)
{
	CFileUtil	cFileUtil;
	bool		bResult;

	bResult = cFileUtil.Copy(TEST_HCP65_BLANK_SD_CARD, szImage);
	bResult = bResult && (!szName || FatPutFileOnImage(szImage, szName, (uint8*)szText, strlen(szText)));
	AssertTrue(bResult);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// uiClusters of uiClusterSize bytes in KB, as the shell's df works it out
// (a cluster of 512 bytes is half a KB).
//
//////////////////////////////////////////////////////////////////////////
static unsigned int TestKernalKB(uint32 uiClusters, uint32 uiClusterSize)
{
	return (unsigned int)((uiClusterSize >= 1024) ? uiClusters * (uiClusterSize / 1024) : uiClusters / 2);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the card image szImage has a partition table with one partition,
// of uiType, and the volume's boot sector is where it says.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalHasPartition(const char* szImage, uint8 uiType)
{
	CDiskFile				cImage;
	uint8					auiSector[512];
	SFatPartitionEntry		asEntries[4];
	SFatPartitionEntry		sNone;
	SFatBIOSParameterBlock	sBPB;
	bool					bResult;

	cImage.Init(szImage);
	bResult = cImage.Open(EFM_Read) && (cImage.Read(auiSector, 512, 1) == 1);
	if (bResult)
	{
		memcpy(asEntries, &auiSector[FAT_PARTITION_TABLE_OFFSET], sizeof(asEntries));
		memset(&sNone, 0, sizeof(sNone));
		bResult = (auiSector[510] == 0x55) && (auiSector[511] == 0xAA) && (asEntries[0].uiPartitionType == uiType) &&
			(asEntries[0].uiLBAFirstSector != 0) && (memcmp(&asEntries[1], &sNone, sizeof(sNone)) == 0) &&
			cImage.Seek((filePos)asEntries[0].uiLBAFirstSector * 512, EFSO_SET) && (cImage.Read(&sBPB, sizeof(sBPB), 1) == 1) &&
			(sBPB.uiNumHiddenSectors == asEntries[0].uiLBAFirstSector) && (sBPB.uiBytsPerSector == 512);
	}
	cImage.Close();
	cImage.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the shell's df wrote the line of the card in iSocket of pcBoard,
// named szName ("" the system card): its size, used and free space in KB
// as the host counts them from the card's FAT, and its label szLabel.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalHasDfLine(CHCP65SDCard* pcBoard, int iSocket, const char* szName, const char* szLabel, CChars* pszOutput)
{
	uint32	uiClusters;
	uint32	uiFree;
	uint32	uiClusterSize;
	char	szLine[100];

	if (!pcBoard->SaveCard(TEST_HCP65_CARDS_SPACE_IMAGE, iSocket) ||
		!FatGetSpaceFromImage(TEST_HCP65_CARDS_SPACE_IMAGE, &uiClusters, &uiFree, &uiClusterSize))
	{
		return false;
	}
	snprintf(szLine, sizeof(szLine), "\n/%-7s%11u%11u%11u  %s\n", szName, TestKernalKB(uiClusters, uiClusterSize),
		TestKernalKB(uiClusters - uiFree, uiClusterSize), TestKernalKB(uiFree, uiClusterSize), szLabel);
	return TestShellHas(pszOutput, szLine);
}


//////////////////////////////////////////////////////////////////////////
//
// How much of the kernal's heap is used, as the shell's free says.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalHeapUsed(STestShell* psShell, CChars* pszOutput)
{
	const char*	szHeap;

	AssertTrue(TestShellCommand(psShell, "free", pszOutput));
	szHeap = strstr(pszOutput->Text(), "Kernal heap");
	AssertNotNull(szHeap);
	return szHeap ? (uint32)strtoul(szHeap + strlen("Kernal heap"), NULL, 10) : 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The bytes of the large file copied from card to card.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalCardsLargeBytes(uint8* puiData)
{
	int		i;

	for (i = 0; i < TEST_HCP65_CARDS_LARGE_SIZE; i++)
	{
		puiData[i] = (uint8)(i * 7 + i / 512);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A file of many sectors copied from socket 1's card to the second
// board's: a cluster's sectors are written as a run, and all of it is
// there.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalCardsLargeFile(STestShell* psShell, CHCP65SDCard* pcSecond, CChars* pszOutput)
{
	uint8*	puiData;
	void*	pvKept;
	size	uiKept;
	uint32	uiRuns;

	uiRuns = pcSecond->NumWriteRuns();
	AssertTrue(TestShellCommand(psShell, "cp /sd1/large.bin /sd1.1/large.bin", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n30000 bytes copied.\n"));
	AssertTrue(TestShellCommand(psShell, "umount /sd1.1", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n/sd1.1 can be taken out.\n"));
	AssertTrue(pcSecond->NumWriteRuns() > uiRuns);
	AssertTrue(pcSecond->SaveCard(TEST_HCP65_CARDS_SAVED_IMAGE, TEST_HCP65_CARDS_SECOND_SOCKET));
	pvKept = NULL;
	uiKept = 0;
	AssertTrue(FatGetFileFromImage(TEST_HCP65_CARDS_SAVED_IMAGE, "\\LARGE.BIN", &pvKept, &uiKept));
	AssertSize(TEST_HCP65_CARDS_LARGE_SIZE, uiKept);
	if (pvKept && (uiKept == TEST_HCP65_CARDS_LARGE_SIZE))
	{
		puiData = (uint8*)malloc(TEST_HCP65_CARDS_LARGE_SIZE);
		TestKernalCardsLargeBytes(puiData);
		AssertMemory(puiData, pvKept, TEST_HCP65_CARDS_LARGE_SIZE);
		free(puiData);
	}
	free(pvKept);
}


//////////////////////////////////////////////////////////////////////////
//
// A card that is busy for a while after each sector written to it (socket
// 3's, formatted and not mounted): the kernal waits until it isn't, so
// every sector is taken, as the card refuses a command while it is busy.
// One that is busy for ever fails the write, and once it isn't the card
// is written again.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalCardsBusy(STestShell* psShell, CHCP65SDCard* pcBoard, CChars* pszOutput)
{
	void*	pvKept;
	size	uiKept;

	pcBoard->SetWriteBusy(TEST_HCP65_CARDS_BUSY_CLOCKS, 3);
	AssertTrue(TestShellCommand(psShell, "cp /sd1/data.txt /sd3/busy.txt", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n10 bytes copied.\n"));
	AssertTrue(TestShellCommand(psShell, "umount /sd3", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n/sd3 can be taken out.\n"));
	AssertTrue(pcBoard->SaveCard(TEST_HCP65_CARDS_SAVED_IMAGE, 3));
	pvKept = NULL;
	uiKept = 0;
	AssertTrue(FatGetFileFromImage(TEST_HCP65_CARDS_SAVED_IMAGE, "\\BUSY.TXT", &pvKept, &uiKept));
	AssertSize(10, uiKept);
	if (pvKept)
	{
		AssertMemory("On card 1\n", pvKept, 10);
		free(pvKept);
	}

	pcBoard->SetWriteBusy(TEST_HCP65_CARDS_BUSY_FOREVER, 3);
	AssertTrue(TestShellCommand(psShell, "cp /sd1/data.txt /sd3/never.txt", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n/sd3/never.txt couldn't be written.\n"));
	AssertFalse(TestShellHas(pszOutput, "copied"));

	//Another card in its place: the one that never finished is taken out.
	pcBoard->SetWriteBusy(TEST_HCP65_CARDS_BUSY_CLOCKS, 3);
	pcBoard->RemoveCard(3);
	TestShellCommand(psShell, "umount /sd3", pszOutput);
	AssertTrue(pcBoard->InsertCard(TEST_HCP65_CARDS_FAT16_IMAGE, false, 3));
	AssertTrue(TestShellCommand(psShell, "mkfs -y /sd3 after", pszOutput, TEST_HCP65_CARDS_FORMAT_RUNS));
	AssertTrue(TestShellHas(pszOutput, "\n/sd3 is formatted.\n"));
	AssertTrue(TestShellCommand(psShell, "umount /sd3", pszOutput));
	AssertTrue(TestShellHas(pszOutput, "\n/sd3 can be taken out.\n"));
}


//////////////////////////////////////////////////////////////////////////
//
// Every SD card a volume, on Cards.xml's machine: the system card in socket
// 0 of its first SD Card Board (the first card with a volume, which the
// kernal boots from), a card with \DATA.TXT in socket 1, none in socket 2,
// one without a volume in socket 3, and an empty card in socket 1 of its
// second board.  The system card's root has a directory SD1, which the card
// hides.  Programs/CardsTest, run from the shell, checks the calls (the
// root's listing, reading and writing, a card that can't be unmounted while
// a file on it is open, a rename across cards); what it wrote is read off
// the second board's card.  Then the shell lists, copies across cards and
// unmounts one, which is changed for another and mounted again by a path.
// A mounted card's volume and caches are on the kernal's heap, all given
// back when it is unmounted.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalCards(STestKernal* psKernal)
{
	STestShell		sShell;
	CChars			szOutput;
	CHCP65SDCard*	pcFirst;
	CHCP65SDCard*	pcSecond;
	void*			pvKept;
	size			uiKept;
	uint32			uiNoCards;
	uint32			uiTwoCards;
	uint32			uiRuns;
	uint8			auiLarge[TEST_HCP65_CARDS_LARGE_SIZE];
	uint32			uiClusters;
	uint32			uiFree;
	uint32			uiClusterSize;

	TestKernalCardsLargeBytes(auiLarge);
	if (!TestKernalPutSystemFiles() ||
		!TestKernalPutExe(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_CARDS_PATH, TEST_HCP65_CARDS_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!FatPutFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, "\\SD1\\HIDDEN.TXT", (uint8*)"Hidden\n", 7) ||
		!TestKernalMakeDataCard(TEST_HCP65_CARDS_DATA_IMAGE, "\\DATA.TXT", "On card 1\n") ||
		!FatPutFileOnImage(TEST_HCP65_CARDS_DATA_IMAGE, "\\LARGE.BIN", auiLarge, TEST_HCP65_CARDS_LARGE_SIZE) ||
		!TestKernalMakeDataCard(TEST_HCP65_CARDS_OTHER_IMAGE, "\\OTHER.TXT", "Another card\n") ||
		!TestKernalMakeDataCard(TEST_HCP65_CARDS_SECOND_IMAGE, NULL, NULL) ||
		!TestKernalWriteZerosCard(TEST_HCP65_CARDS_BLANK_IMAGE) ||
		!TestKernalWriteZerosCard(TEST_HCP65_CARDS_FAT16_IMAGE, TEST_HCP65_CARDS_FAT16_SIZE) ||
		!TestKernalWriteZerosCard(TEST_HCP65_CARDS_FAT32_IMAGE, TEST_HCP65_CARDS_FAT32_SIZE))
	{
		AssertTrue(false);
		return;
	}
	szOutput.Init();
	if (!TestKernalStartShellOn(psKernal, &sShell, TEST_HCP65_CARDS_MACHINE, &szOutput))
	{
		szOutput.Kill();
		return;
	}
	pcFirst = (CHCP65SDCard*)TestKernalBoard(&sShell.cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	pcSecond = (CHCP65SDCard*)TestKernalBoard(&sShell.cMainboard, TEST_HCP65_CARDS_SECOND_BOARD, HCP65_SD_NAME);
	uiNoCards = TestKernalHeapUsed(&sShell, &szOutput);

	//The root lists the cards that came up without mounting them (none of the kernal's heap): sockets 1 and 3 of the
	//first board, though 3's has no volume, and the second board's socket 1; not the system card's socket or socket 2.
	AssertTrue(TestShellCommand(&sShell, "ls /", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n            SD1/\n"));
	AssertTrue(TestShellHas(&szOutput, "\n            SD3/\n"));
	AssertTrue(TestShellHas(&szOutput, "\n            SD1.1/\n"));
	AssertFalse(TestShellHas(&szOutput, "SD0/"));
	AssertFalse(TestShellHas(&szOutput, "SD2/"));
	AssertInt(uiNoCards, TestKernalHeapUsed(&sShell, &szOutput));

	//The program's checks, then what it left on the second board's card.
	AssertTrue(TestShellCommand(&sShell, "/cardstst/cards.exe", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\ncards.exe: every check passed\n"));
	AssertTrue(pcSecond->SaveCard(TEST_HCP65_CARDS_SAVED_IMAGE, TEST_HCP65_CARDS_SECOND_SOCKET));
	pvKept = NULL;
	uiKept = 0;
	AssertTrue(FatGetFileFromImage(TEST_HCP65_CARDS_SAVED_IMAGE, "\\DIR\\KEPT.TXT", &pvKept, &uiKept));
	AssertSize(8, uiKept);
	if (pvKept)
	{
		AssertMemory("Written\n", pvKept, 8);
		free(pvKept);
	}

	//The root lists the cards (cards.exe unmounted the second board's, letting it go, so only a path brings it up and
	//mounts it again; and found socket 3's card had no volume), without dates.
	AssertTrue(TestShellCommand(&sShell, "ls /", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n            SD1/\n"));
	AssertFalse(TestShellHas(&szOutput, "SD1.1/"));
	AssertFalse(TestShellHas(&szOutput, "SD3/"));
	AssertTrue(TestShellCommand(&sShell, "ls /sd1.1", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n            DIR/\n"));
	AssertTrue(TestShellCommand(&sShell, "ls -l /", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n                              SD1/\n"));
	AssertTrue(TestShellHas(&szOutput, "\n                              SD1.1/\n"));
	AssertTrue(TestShellCommand(&sShell, "ls /sd1", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "DATA.TXT"));
	AssertFalse(TestShellHas(&szOutput, "HIDDEN.TXT"));

	//Copied from one card to another, and read back.
	AssertTrue(TestShellCommand(&sShell, "cp /sd1/data.txt /sd1.1/copy.txt", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n10 bytes copied.\n"));
	AssertTrue(TestShellCommand(&sShell, "cat /sd1.1/copy.txt", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nOn card 1\n"));
	uiTwoCards = TestKernalHeapUsed(&sShell, &szOutput);
	AssertTrue(uiTwoCards > uiNoCards);
	AssertTrue(uiTwoCards - uiNoCards <= 2 * TEST_HCP65_CARDS_HEAP);

	//Each volume's space, as the host counts it from the card's FAT: the system card, then the mounted cards; or the
	//card a path is on.
	AssertTrue(TestShellCommand(&sShell, "df", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nCard        Size KB    Used KB    Free KB  Label\n"));
	AssertTrue(TestKernalHasDfLine(pcFirst, 0, "", "HCP65", &szOutput));
	AssertTrue(TestKernalHasDfLine(pcFirst, 1, "SD1", "HCP65", &szOutput));
	AssertTrue(TestKernalHasDfLine(pcSecond, TEST_HCP65_CARDS_SECOND_SOCKET, "SD1.1", "HCP65", &szOutput));
	AssertTrue(TestShellCommand(&sShell, "df /sd1.1/dir", &szOutput));
	AssertTrue(TestKernalHasDfLine(pcSecond, TEST_HCP65_CARDS_SECOND_SOCKET, "SD1.1", "HCP65", &szOutput));
	AssertFalse(TestShellHas(&szOutput, "\n/SD1 "));
	AssertTrue(TestShellCommand(&sShell, "df /sd3", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\ndf: /sd3 isn't on a card.\n"));

	//Cards without a volume formatted.  One of 1MB is too small for FAT; one of 16MB too small for FAT32, so FAT16; one
	//of 40MB FAT32, labelled in capitals: then it is mounted and empty, and written.  A card in use, the system card and
	//a socket with no card can't be (cards.exe), nor can a label of more than eleven characters.
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd3", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nmkfs: /sd3 couldn't be formatted.\n"));
	AssertFalse(TestShellHas(&szOutput, "(y/n)"));

	//Changed without umount for a card with a volume, it is brought up again to be read, so it is asked about; then
	//changed back, and changed again for one without.
	pcFirst->RemoveCard(3);
	AssertTrue(pcFirst->InsertCard(TEST_HCP65_CARDS_OTHER_IMAGE, false, 3));
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd3\rn", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/sd3 is labelled HCP65 and has "));
	AssertTrue(TestShellHas(&szOutput, "(y/n) n\n/sd3 is left as it was.\n"));
	AssertTrue(TestShellCommand(&sShell, "umount /sd3", &szOutput));
	pcFirst->RemoveCard(3);
	AssertTrue(pcFirst->InsertCard(TEST_HCP65_CARDS_BLANK_IMAGE, false, 3));
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd3", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nmkfs: /sd3 couldn't be formatted.\n"));
	pcFirst->RemoveCard(3);
	AssertTrue(pcFirst->InsertCard(TEST_HCP65_CARDS_FAT16_IMAGE, false, 3));
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd3 sixteen", &szOutput, TEST_HCP65_CARDS_FORMAT_RUNS));
	AssertTrue(TestShellHas(&szOutput, "\n/sd3 is formatted.\n"));
	AssertTrue(TestShellCommand(&sShell, "df /sd3", &szOutput));
	AssertTrue(TestKernalHasDfLine(pcFirst, 3, "SD3", "SIXTEEN", &szOutput));

	//A card with a volume is formatted only if y is answered (what is typed after the command's Enter); n, a line dropped
	//with Ctrl-C and an empty one leave it as it was.  With -y it isn't asked.
	AssertTrue(TestShellCommand(&sShell, "cp /sd1/data.txt /sd3/old.txt", &szOutput));
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd3 other\rn", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/sd3 is labelled SIXTEEN and has "));
	AssertFalse(TestShellHas(&szOutput, " has 0 KB used."));
	AssertTrue(TestShellHas(&szOutput, " KB used.\nFormat it, losing what is on it? (y/n) n\n/sd3 is left as it was.\n"));
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd3 other\ry\x03", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/sd3 is left as it was.\n"));
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd3 other\r", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/sd3 is left as it was.\n"));
	AssertTrue(TestShellCommand(&sShell, "cat /sd3/old.txt", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nOn card 1\n"));
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd3 other\ry", &szOutput, TEST_HCP65_CARDS_FORMAT_RUNS));
	AssertTrue(TestShellHas(&szOutput, "(y/n) y\n/sd3 is formatted.\n"));
	AssertTrue(TestShellCommand(&sShell, "cat /sd3/old.txt", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/sd3/old.txt isn't there.\n"));
	AssertTrue(TestShellCommand(&sShell, "df /sd3", &szOutput));
	AssertTrue(TestKernalHasDfLine(pcFirst, 3, "SD3", "OTHER", &szOutput));
	AssertTrue(TestShellCommand(&sShell, "mkfs -y /sd3", &szOutput, TEST_HCP65_CARDS_FORMAT_RUNS));
	AssertFalse(TestShellHas(&szOutput, "(y/n)"));
	AssertTrue(TestShellHas(&szOutput, "\n/sd3 is formatted.\n"));
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd3\rn", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/sd3 is labelled NO NAME and has "));		//FAT's word for none.
	AssertTrue(TestShellCommand(&sShell, "mkfs -y", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nUse: mkfs [-y] <card> [label]\n"));
	AssertTrue(TestShellCommand(&sShell, "umount /sd3", &szOutput));
	AssertTrue(pcFirst->SaveCard(TEST_HCP65_CARDS_SAVED_IMAGE, 3));
	AssertTrue(FatGetSpaceFromImage(TEST_HCP65_CARDS_SAVED_IMAGE, &uiClusters, &uiFree, &uiClusterSize));
	AssertTrue(uiClusters <= FAT16_MAX_CLUSTERS);
	AssertTrue(TestKernalHasPartition(TEST_HCP65_CARDS_SAVED_IMAGE, FAT_PARTITION_TYPE_FAT16_LBA));
	pcFirst->RemoveCard(3);
	AssertTrue(pcFirst->InsertCard(TEST_HCP65_CARDS_FAT32_IMAGE, false, 3));
	uiRuns = pcFirst->NumWriteRuns();
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd3 fresh", &szOutput, TEST_HCP65_CARDS_FORMAT_RUNS));
	AssertTrue(pcFirst->NumWriteRuns() > uiRuns);
	AssertTrue(TestShellHas(&szOutput, "\n/sd3 is formatted.\n"));
	AssertTrue(TestShellCommand(&sShell, "ls /sd3", &szOutput));
	AssertFalse(TestShellHas(&szOutput, ".TXT"));
	AssertTrue(TestShellCommand(&sShell, "cp /sd1/data.txt /sd3/new.txt", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n10 bytes copied.\n"));
	AssertTrue(TestShellCommand(&sShell, "df /sd3", &szOutput));
	AssertTrue(TestKernalHasDfLine(pcFirst, 3, "SD3", "FRESH", &szOutput));
	AssertTrue(TestShellCommand(&sShell, "mkfs /", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nmkfs: / isn't a card.\n"));
	AssertFalse(TestShellHas(&szOutput, "(y/n)"));
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd1/dir", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nmkfs: /sd1/dir isn't a card.\n"));
	AssertFalse(TestShellHas(&szOutput, "(y/n)"));
	AssertTrue(TestShellCommand(&sShell, "mkfs /sd3 twelve_chars", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\nmkfs: a label is 11 characters at most.\n"));
	AssertTrue(TestShellCommand(&sShell, "umount /sd3", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/sd3 can be taken out.\n"));
	AssertTrue(pcFirst->SaveCard(TEST_HCP65_CARDS_SAVED_IMAGE, 3));
	pvKept = NULL;
	uiKept = 0;
	AssertTrue(FatGetFileFromImage(TEST_HCP65_CARDS_SAVED_IMAGE, "\\NEW.TXT", &pvKept, &uiKept));
	AssertSize(10, uiKept);
	if (pvKept)
	{
		AssertMemory("On card 1\n", pvKept, 10);
		free(pvKept);
	}
	AssertTrue(FatGetSpaceFromImage(TEST_HCP65_CARDS_SAVED_IMAGE, &uiClusters, &uiFree, &uiClusterSize));
	AssertTrue(uiClusters > FAT16_MAX_CLUSTERS);
	AssertTrue(TestKernalHasPartition(TEST_HCP65_CARDS_SAVED_IMAGE, FAT_PARTITION_TYPE_FAT32_LBA));
	TestKernalCardsBusy(&sShell, pcFirst, &szOutput);

	TestKernalCardsLargeFile(&sShell, pcSecond, &szOutput);

	//Only a card is unmounted; then it can be changed, and a path mounts the new one.
	AssertTrue(TestShellCommand(&sShell, "umount /os", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\numount: /os isn't a card.\n"));
	AssertTrue(TestShellCommand(&sShell, "umount /sd1", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/sd1 can be taken out.\n"));
	pcFirst->RemoveCard(1);
	AssertTrue(pcFirst->InsertCard(TEST_HCP65_CARDS_OTHER_IMAGE, false, 1));
	AssertTrue(TestShellCommand(&sShell, "ls /sd1", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "OTHER.TXT"));
	AssertFalse(TestShellHas(&szOutput, "DATA.TXT"));
	AssertTrue(TestShellCommand(&sShell, "umount /sd1.1", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/sd1.1 can be taken out.\n"));
	AssertTrue(pcSecond->SaveCard(TEST_HCP65_CARDS_SAVED_IMAGE, TEST_HCP65_CARDS_SECOND_SOCKET));
	pvKept = NULL;
	uiKept = 0;
	AssertTrue(FatGetFileFromImage(TEST_HCP65_CARDS_SAVED_IMAGE, "\\COPY.TXT", &pvKept, &uiKept));
	AssertSize(10, uiKept);
	free(pvKept);

	//Nothing is kept on the kernal's heap: not by a file that isn't there (Open's cluster cache, given back by Close),
	//nor by a card once it is unmounted.
	AssertTrue(TestShellCommand(&sShell, "cat /missing.txt", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/missing.txt isn't there.\n"));
	AssertTrue(TestShellCommand(&sShell, "cat /sd1/missing.txt", &szOutput));
	AssertTrue(TestShellCommand(&sShell, "cat /sd2/missing.txt", &szOutput));
	AssertTrue(TestShellCommand(&sShell, "umount /sd1", &szOutput));
	AssertTrue(TestShellHas(&szOutput, "\n/sd1 can be taken out.\n"));
	AssertInt(uiNoCards, TestKernalHeapUsed(&sShell, &szOutput));

	pcFirst->RemoveCard(1);
	pcFirst->RemoveCard(3);
	pcFirst->RemoveCard(0);
	pcSecond->RemoveCard(TEST_HCP65_CARDS_SECOND_SOCKET);
	TestKernalStopShellOn(&sShell);
	szOutput.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// puiFile, a chunk file as an executable or a driver is, damaged so that
// each part of reading it fails: its first uiSize bytes that are left.
//
//////////////////////////////////////////////////////////////////////////
#define TEST_KERNAL_DAMAGES			5
#define TEST_KERNAL_RESULT_BAD_FILE	2		//HCP65User.h's KERNAL_RESULT_BAD_FILE.


static size TestKernalDamage(uint8* puiFile, size uiSize, int iDamage)
{
	CChunkHeader*	psFile;
	CChunkHeader*	psFirst;
	SChunkIndex*	psIndex;
	filePos			iData;
	size			ui;

	psFile = (CChunkHeader*)&puiFile[sizeof(SChunkFileHeader)];
	psFirst = &psFile[1];
	switch (iDamage)
	{
	case 0:		//Cut short: the names, at its end, can't be read.
		return uiSize / 2;

	case 1:		//The file's own chunk isn't one.
		psFile->muiMagic++;
		break;

	case 2:		//Its index can't be read.
		psFile->miChunkIndexPos = (filePos)uiSize;
		break;

	case 3:		//The first chunk in it isn't one.
		psFirst->muiMagic++;
		break;

	default:	//The index says the first is at the file's end, where there isn't room for a chunk's header.
		iData = (filePos)(sizeof(SChunkFileHeader) + 2 * sizeof(CChunkHeader));
		for (ui = (size)psFile->miChunkIndexPos; ui + sizeof(filePos) <= uiSize; ui++)
		{
			if (memcmp(&puiFile[ui], &iData, sizeof(filePos)) == 0)
			{
				psIndex = (SChunkIndex*)&puiFile[ui - offsetof(SChunkIndex, miChunkDataPos)];
				iData = (filePos)(uiSize + sizeof(CChunkHeader) / 2);
				memcpy(&psIndex->miChunkDataPos, &iData, sizeof(filePos));
				return uiSize;
			}
		}
		AssertTrue(false);
	}
	return uiSize;
}


//////////////////////////////////////////////////////////////////////////
//
// The card's szFile written on it as szDamaged, damaged.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalPutDamaged(const char* szFile, const char* szDamaged, int iDamage)
{
	void*	pvFile;
	size	uiSize;
	bool	bResult;

	if (!FatGetFileFromImage(TEST_HCP65_SYSTEM_CARD_IMAGE, szFile, &pvFile, &uiSize))
	{
		return false;
	}
	uiSize = TestKernalDamage((uint8*)pvFile, uiSize, iDamage);
	bResult = FatPutFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, szDamaged, pvFile, uiSize);
	free(pvFile);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Damaged executables are refused, and the kernal's heap has back all that
// reading them took: each damaged copy of print.exe is run from the shell,
// again and again.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalDamaged(STestKernal* psKernal)
{
	STestShell	sShell;
	CChars		szOutput;
	char		szCommand[16];
	char		szRefused[40];
	uint32		uiUsed;
	int			i;
	int			j;

	if (!TestKernalPutSystemFiles())
	{
		return;
	}
	for (i = 0; i < TEST_KERNAL_DAMAGES; i++)
	{
		sprintf(szCommand, "\\bad%d.exe", i);
		AssertTrue(TestKernalPutDamaged(TEST_HCP65_PRINT_PATH, szCommand, i));
	}

	szOutput.Init();
	if (TestKernalStartShellOn(psKernal, &sShell, TEST_HCP65_SHELL_MACHINE, &szOutput))
	{
		AssertTrue(TestShellCommand(&sShell, "/print.exe 15", &szOutput));
		//The card's sector cache has a slot more, which it keeps, once a walk has gone from one of the directory's sectors to
		//the next: listing it all does that before the heap is measured.
		AssertTrue(TestShellCommand(&sShell, "ls /", &szOutput));
		uiUsed = TestKernalHeapUsed(&sShell, &szOutput);
		for (i = 0; i < TEST_KERNAL_DAMAGES; i++)
		{
			sprintf(szCommand, "/bad%d.exe", i);
			sprintf(szRefused, "/bad%d.exe couldn't be run (%d).", i, TEST_KERNAL_RESULT_BAD_FILE);
			for (j = 0; j < 3; j++)
			{
				AssertTrue(TestShellCommand(&sShell, szCommand, &szOutput));
				AssertTrue(TestShellHas(&szOutput, szRefused));
			}
			AssertInt(uiUsed, TestKernalHeapUsed(&sShell, &szOutput));
		}
		AssertTrue(TestShellCommand(&sShell, "/print.exe 15 a", &szOutput));
		AssertTrue(TestShellHas(&szOutput, "3 [" TEST_HCP65_PRINT_PATH "] [15] [a]\n"));
		AssertInt(uiUsed, TestKernalHeapUsed(&sShell, &szOutput));
		TestKernalStopShellOn(&sShell);
	}
	szOutput.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The card's driver file szPath, changed: without a uiSize its first
// relocation of the kind iDamage wants is spoilt, one that imports a name
// (to one the kernal doesn't export) or one of the module's own places (to
// a byte, which can't hold it), so it is refused once it has its MPU RAM;
// with one its section is that big.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalChangeDriver(const char* szPath, int iDamage, uint32 uiSize)
{
	CAsm65Object		cObject;
	CArrayUint8			acFile;
	SAsm65Relocation*	psRelocation;
	void*				pvFile;
	size				uiFile;
	size				i;
	bool				bChanged;

	if (!FatGetFileFromImage(TEST_HCP65_SYSTEM_CARD_IMAGE, szPath, &pvFile, &uiFile))
	{
		return false;
	}
	cObject.Init("");
	bChanged = cObject.Read(MemoryFile(pvFile, uiFile)) && (cObject.NumSections() == 1);
	if (bChanged && (uiSize != 0))
	{
		bChanged = (uiSize >= cObject.GetSection(0)->uiSize);
		cObject.GetSection(0)->uiSize = uiSize;
	}
	else if (bChanged)
	{
		bChanged = false;
		for (i = 0; (i < cObject.NumRelocations()) && !bChanged; i++)
		{
			psRelocation = cObject.GetRelocation(i);
			if ((iDamage == TEST_KERNAL_LOAD_MISSING_EXPORT) && (psRelocation->iTargetSection == ASM65_TARGET_SYMBOL))
			{
				psRelocation->uiTargetSymbol = cObject.PutSymbol("_KernalNowhere");
				bChanged = true;
			}
			else if ((iDamage == TEST_KERNAL_LOAD_BAD_RELOCATION) && (psRelocation->iTargetSection == 0) && (psRelocation->uiForm == ASM65RF_Plain) && !psRelocation->bRelative)
			{
				psRelocation->uiBytes = 1;
				bChanged = true;
			}
		}
	}
	acFile.Init();
	bChanged = bChanged && cObject.WriteBytes(&acFile);
	bChanged = bChanged && FatPutFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, szPath, acFile.GetData(), acFile.NumElements());
	acFile.Kill();
	cObject.Kill();
	free(pvFile);
	return bChanged;
}


//////////////////////////////////////////////////////////////////////////
//
// Boots to the shell's first prompt with the Blitter Board's driver file as
// it is on the card, which must fail to load for the reason iError.  The
// kernal's heap used then, and where the drivers loaded after it are.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDamagedDriver(STestKernal* psKernal, int iError, uint32* puiUsed, uint32* puiUART, uint32* puiSound)
{
	STestShell			sShell;
	STestKernalStatus	sStatus;
	CHCP65DebugPort*	pcPort;
	CChars				szOutput;

	*puiUsed = 0;
	*puiUART = 0;
	*puiSound = 0;
	szOutput.Init();
	if (TestKernalStartShellOn(psKernal, &sShell, TEST_HCP65_DAMAGED_MACHINE, &szOutput))
	{
		TestKernalReadStatus(sShell.cHCP65.GetMPURAM(), sShell.uiStatus, &sStatus);
		AssertInt(iError, sStatus.uiDriverError);
		AssertInt((1 << TEST_HCP65_UART_SOCKET) | (1 << TEST_HCP65_AUDIO2_SOCKET), sStatus.uiLoadedDrivers);
		pcPort = sShell.cHCP65.GetDebugPort();
		AssertSize(2, pcPort->NumDrivers());
		if (pcPort->NumDrivers() == 2)
		{
			AssertString(TEST_HCP65_UART_DRIVER_PATH, pcPort->GetDriver(0)->szName);
			AssertString(TEST_HCP65_SOUND_DRIVER_PATH, pcPort->GetDriver(1)->szName);
			*puiUART = pcPort->GetDriver(0)->uiAddress;
			*puiSound = pcPort->GetDriver(1)->uiAddress;
		}
		*puiUsed = TestKernalHeapUsed(&sShell, &szOutput);
		TestKernalStopShellOn(&sShell);
	}
	szOutput.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A driver file that can't be loaded takes nothing from the drivers after
// it: a board's driver is loaded once, so the machine is booted with each
// damaged copy of the Blitter Board's, the first loaded.  The kernal's heap
// has as much used, and the UART Board's and Audio Board's drivers are at
// the same places, as when the file is a single byte, for which nothing is
// taken.  The Audio Board's is made as big as the rest of the kernal's bank,
// which the UART Board's is in: it must go in the next, though a driver too
// big for any place was refused before them.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalDamagedDrivers(STestKernal* psKernal)
{
	static const int	aiErrors[] = { TEST_KERNAL_LOAD_BAD_FILE, TEST_KERNAL_LOAD_BAD_FILE, TEST_KERNAL_LOAD_BAD_FILE, TEST_KERNAL_LOAD_MISSING_EXPORT, TEST_KERNAL_LOAD_BAD_RELOCATION, TEST_KERNAL_LOAD_NO_MEMORY };
	void*				pvDriver;
	size				uiDriver;
	uint32				uiStart;
	uint32				uiFirstUsed;
	uint32				uiUsed;
	uint32				uiUART;
	uint32				uiSound;
	int					i;

	if (!TestKernalPutSystemFiles())
	{
		return;
	}
	uiStart = (psKernal->uiKernalEnd + 3) & ~(uint32)3;
	AssertTrue(TestKernalChangeDriver(TEST_HCP65_SOUND_DRIVER_PATH, 0, 0x10000 - (uiStart & 0xFFFF)));
	AssertTrue(FatGetFileFromImage(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_BLITTER_DRIVER_PATH, &pvDriver, &uiDriver));

	uiFirstUsed = 0;
	for (i = 0; i < (int)(sizeof(aiErrors) / sizeof(aiErrors[0])); i++)
	{
		AssertTrue(FatPutFileOnImage(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_BLITTER_DRIVER_PATH, pvDriver, (i == 0) ? 1 : uiDriver));
		if ((i == 1) || (i == 2))
		{
			//Its own chunk isn't one, then the first in it isn't.
			AssertTrue(TestKernalPutDamaged(TEST_HCP65_BLITTER_DRIVER_PATH, TEST_HCP65_BLITTER_DRIVER_PATH, (i == 1) ? 1 : 4));
		}
		else if (i > 2)
		{
			AssertTrue(TestKernalChangeDriver(TEST_HCP65_BLITTER_DRIVER_PATH, aiErrors[i], (aiErrors[i] == TEST_KERNAL_LOAD_NO_MEMORY) ? 0x20000 : 0));
		}
		TestKernalDamagedDriver(psKernal, aiErrors[i], &uiUsed, &uiUART, &uiSound);
		if (i == 0)
		{
			uiFirstUsed = uiUsed;
		}
		AssertInt(uiFirstUsed, uiUsed);
		AssertInt(uiStart, uiUART);
		AssertInt((uiStart & 0xFF0000) + 0x10000, uiSound);
	}
	free(pvDriver);
}


//////////////////////////////////////////////////////////////////////////
//
// A program built with exceptions (Programs/ExceptionsTest), run by the
// kernal from Output/ExceptionsCard.img as \excepts.exe: it catches an
// exception thrown two calls down, then lets one leave main, which the
// start up (UserStart.asm) sends to std::terminate; the handler the program
// set exits with 77.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalExceptions(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	STestKernalStatus	sStatus;
	uint8*				puiRAM;
	uint32				uiStatus;
	int					i;

	if (!TestKernalCopyBlankCard(TEST_HCP65_EXCEPTIONS_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_EXCEPTIONS_CARD_IMAGE, TEST_HCP65_EXCEPTIONS_PATH, TEST_HCP65_EXCEPTIONS_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false, true))
	{
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_EXCEPTIONS_CARD_IMAGE, TEST_HCP65_EXCEPTIONS_PATH, 0, &uiStatus);

	cHCP65.Init(TEST_HCP65_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_EXCEPTIONS_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	TestKernalStart(&cHCP65, psKernal);
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_HCP65_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_HCP65_RUN_CYCLES);
		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	//(The kernal stops once its boot program has exited with anything but 0.)
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(TEST_HCP65_EXCEPTIONS_EXIT, sStatus.uiExitCode);
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Boots the Large machine (szMachine, whose card is szImage: Large.xml's
// LargeCard.img unless they are given) with szStartUp in the card's
// STARTUP.TXT, and runs it until the start up has finished (the kernal
// stops when it fails, so a missing program stops it).  The cycles to
// when the start up program started go in *puiStarted (to when the start
// up finished if it never did), and its status in *psStatus.  With
// bWriteBack what the kernal wrote to the card is written back to
// szImage, and first saved to a copy (an emulator's --keep-card), which
// must be the same; the debug port must say every process has finished,
// with the start up program's exit code (an emulator's --exit-when-done).
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalBootLarge(STestKernal* psKernal, const char* szStartUp, uint64* puiStarted, STestKernalStatus* psStatus, const char* szImage, const char* szMachine, bool bWriteBack, STestLowInterrupts* psInterrupts)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CHCP65UART*			pcRS232;
	CHCP65DebugPort*	pcPort;
	uint8				auiUART[TEST_HCP65_LOW_UART_BYTES];
	uint8				uiReady;
	SDebugProcess		sProcess;
	EDebugProcessEvent	eEvent;
	uint8*				puiRAM;
	uint32				uiStatus;
	int					i;
	int					iExitCode;
	CFileUtil			cFileUtil;

	TestKernalSetStartUp(szImage, szStartUp, 0, &uiStatus);
	cHCP65.Init(TEST_HCP65_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, szMachine))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return false;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_LARGE_SD_SOCKET, HCP65_SD_NAME);
	if (bWriteBack)
	{
		AssertTrue(pcSDCard->InsertCard(szImage, true, TEST_HCP65_CARD_SOCKET));
	}
	pcPort = cHCP65.GetDebugPort();
	TestKernalStart(&cHCP65, psKernal);
	puiRAM = cHCP65.GetMPURAM();
	*puiStarted = 0;
	pcRS232 = NULL;
	if (psInterrupts)
	{
		//The UART's bytes go once the program says it is ready; every IRQ stops at the vector's stub.
		memset(psInterrupts, 0, sizeof(STestLowInterrupts));
		pcRS232 = ((CHCP65UARTBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_LARGE_UART_SOCKET, HCP65_UART_NAME))->GetRS232();
		pcRS232->HostSetCTS(true);
		pcRS232->HostSetDSR(true);
		for (i = 0; i < TEST_HCP65_LOW_UART_BYTES; i++)
		{
			auiUART[i] = (uint8)(i * 13 + 5);
		}
		cHCP65.GetModeBreakpoints(true)->Add(TEST_HCP65_IRQ_ENTRY, true);
	}
	for (i = 0; i < (int)(TEST_HCP65_MAX_RUNS * (TEST_HCP65_RUN_CYCLES / TEST_HCP65_LARGE_STEP)); i++)
	{
		cHCP65.Run(TEST_HCP65_LARGE_STEP);
		if (psInterrupts)
		{
			if ((psInterrupts->uiSent == 0) && (pcRS232->HostReceive(&uiReady, 1) == 1))
			{
				AssertInt(TEST_HCP65_LOW_READY, uiReady);
				pcRS232->HostSend(auiUART, TEST_HCP65_LOW_UART_BYTES);
				psInterrupts->uiSent = TEST_HCP65_LOW_UART_BYTES;
			}
			if (cHCP65.IsAtBreakpoint())
			{
				//The vector pull counted the interrupt depth up: 1 is from user mode, the process ID the one it was in.
				if (cHCP65.GetInterruptDepth() == 1)
				{
					psInterrupts->uiFromUser++;
					psInterrupts->uiFromCopier += (cHCP65.GetProcessID() == TEST_HCP65_COPIER_PROCESS) ? 1 : 0;
				}
				continue;
			}
		}
		while ((*puiStarted == 0) && pcPort->TakeEvent(&eEvent, &sProcess))
		{
			if (eEvent == DPE_Started)
			{
				*puiStarted = cHCP65.NumCycles();
			}
		}
		TestKernalReadStatus(puiRAM, uiStatus, psStatus);
		if (TestKernalIsDone(psStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	if (*puiStarted == 0)
	{
		*puiStarted = cHCP65.NumCycles();
	}
	if (psInterrupts)
	{
		cHCP65.GetModeBreakpoints(true)->Remove(TEST_HCP65_IRQ_ENTRY);
	}

	//The Video Board (socket Z) has the top window; the Memory Boards (Y, V and U) 1, 2 and 0, whose lower 2MB kernel
	//mode can't reach: they are low banks, only ever a program's heap.
	AssertInt(3, cHCP65.GetMemoryChannel()->GetSocketWindow(TEST_HCP65_SOCKET_Z));
	AssertInt(1, cHCP65.GetMemoryChannel()->GetSocketWindow(TEST_HCP65_SOCKET_Y));
	AssertInt(2, cHCP65.GetMemoryChannel()->GetSocketWindow(TEST_HCP65_SOCKET_V));
	AssertInt(0, cHCP65.GetMemoryChannel()->GetSocketWindow(TEST_HCP65_SOCKET_U));
	AssertInt(TEST_HCP65_LARGE_MAIN_BANKS, psStatus->uiMainBanks);
	if (bWriteBack)
	{
		//The status is written just before the program ends.
		for (i = 0; (i < 10) && !pcPort->HasFinished(&iExitCode); i++)
		{
			cHCP65.Run(TEST_HCP65_LARGE_STEP);
		}
		iExitCode = -2;
		AssertTrue(pcPort->HasFinished(&iExitCode));
		AssertInt(psStatus->uiExitCode, iExitCode);

		AssertTrue(pcSDCard->SaveCard(TEST_HCP65_FILES_SAVED, TEST_HCP65_CARD_SOCKET));
		AssertTrue(pcSDCard->Flush());
		AssertTrue(cFileUtil.Compare(TEST_HCP65_FILES_SAVED, szImage));
		cFileUtil.Delete(TEST_HCP65_FILES_SAVED);
	}
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A program of about 5MB (Programs/LargeTest), more than the 2MB code
// area the kernal had before its code and data could go anywhere below
// the maths tables, run by the kernal from Output/LargeCard.img as
// \large.exe on the Large machine (three Memory Boards).  It checks itself
// (its blocks, past bank $40, add up; its heap starts at the bank after
// it; it can't map its own code; it allocates 4MB) and exits with 0.  The
// time its load took is printed: the cycles to its start less those of a
// boot whose start up program isn't on the card.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalLarge(STestKernal* psKernal)
{
	STestKernalStatus	sStatus;
	uint64				uiMissing;
	uint64				uiStarted;

	if (!TestKernalCopyBlankCard(TEST_HCP65_LARGE_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_LARGE_CARD_IMAGE, TEST_HCP65_LARGE_PATH, TEST_HCP65_LARGE_PROGRAM, NULL, TEST_HCP65_LARGE_HEAP, false))
	{
		return;
	}

	//A boot that stops where the load would start, then large.exe's.
	if (!TestKernalBootLarge(psKernal, TEST_HCP65_LARGE_MISSING, &uiMissing, &sStatus))
	{
		return;
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_FAILED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_NOT_FOUND, sStatus.uiBootResult);
	if (!TestKernalBootLarge(psKernal, TEST_HCP65_LARGE_PATH, &uiStarted, &sStatus))
	{
		return;
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertTrue(uiStarted > uiMissing);
	printf("large.exe loaded in about %u cycles (%.2f s at 20MHz)\n", (unsigned int)(uiStarted - uiMissing), (double)(uiStarted - uiMissing) / (double)HCP65_DEFAULT_CLOCK_RATE);
	fflush(stdout);
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's file calls (COP 16) over the card's FAT, with Libc65's
// host.h on them: Programs/FileTest, run as \FILETEST\FILETEST.EXE on the
// Large machine, writes, reads, seeks, appends, cuts, renames, lists and
// removes files and folders relative to its folder, opens every handle
// there is, runs TestLibc65's large stdio read and write over them, copies
// a file put here whose name has an accented letter, and exits with the
// line of the check that failed (0 if none did).  The files it leaves are
// read off the card.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalFiles(STestKernal* psKernal)
{
	STestKernalStatus	sStatus;
	uint64				uiStarted;
	void*				pvKept;
	size				uiKept;
	uint8*				puiCount;
	bool				bSame;
	uint32				i;
	uint32				ui;

	if (!TestKernalCopyBlankCard(TEST_HCP65_FILES_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_FILES_CARD_IMAGE, TEST_HCP65_FILES_PATH, TEST_HCP65_FILES_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!FatPutFileOnImage(TEST_HCP65_FILES_CARD_IMAGE, "\\FILETEST\\" TEST_HCP65_FILES_NAME, (void*)"Put by a PC\n", 12))
	{
		AssertTrue(false);
		return;
	}
	if (!TestKernalBootLarge(psKernal, TEST_HCP65_FILES_PATH, &uiStarted, &sStatus, TEST_HCP65_FILES_CARD_IMAGE, TEST_HCP65_FILES_MACHINE, true))
	{
		AssertTrue(false);
		return;
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);

	pvKept = NULL;
	uiKept = 0;
	AssertTrue(FatGetFileFromImage(TEST_HCP65_FILES_CARD_IMAGE, TEST_HCP65_FILES_KEPT, &pvKept, &uiKept));
	AssertSize(5, uiKept);
	if (pvKept)
	{
		AssertMemory("Kept\n", pvKept, 5);
		free(pvKept);
	}

	pvKept = NULL;
	uiKept = 0;
	AssertTrue(FatGetFileFromImage(TEST_HCP65_FILES_CARD_IMAGE, TEST_HCP65_FILES_COUNT, &pvKept, &uiKept));
	AssertSize(170000, uiKept);
	if (pvKept)
	{
		puiCount = (uint8*)pvKept;
		bSame = true;
		for (i = 0; i < 170000; i++)
		{
			ui = (i < 100000) ? i : i - 100000;
			if (puiCount[i] != (uint8)((ui * 7) + (ui >> 8)))
			{
				bSame = false;
				break;
			}
		}
		AssertTrue(bSame);
		free(pvKept);
	}

	pvKept = NULL;
	uiKept = 0;
	AssertTrue(FatGetFileFromImage(TEST_HCP65_FILES_CARD_IMAGE, TEST_HCP65_FILES_UNCLOSED, &pvKept, &uiKept));
	AssertSize(19, uiKept);
	if (pvKept)
	{
		AssertMemory("Written at the end\n", pvKept, 19);
		free(pvKept);
	}

	pvKept = NULL;
	uiKept = 0;
	AssertTrue(FatGetFileFromImage(TEST_HCP65_FILES_CARD_IMAGE, TEST_HCP65_FILES_NAME_COPY, &pvKept, &uiKept));
	AssertSize(12, uiKept);
	if (pvKept)
	{
		AssertMemory("Put by a PC\n", pvKept, 12);
		free(pvKept);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Window 0's lower 2MB, low banks, which kernel mode can't reach:
// Programs/LowBanksTest, run as \lowbanks.exe on the Large machine's
// boards, runs itself, which takes banks until the kernal gives low ones
// and then moves data into and out of them through the kernal's calls,
// through its copier, and draws images from them on the Video Board.  It
// checks itself, and that every bank is free once that has exited, and
// exits with the line of the check that failed (0 if none did).  The file
// it wrote with its path in low banks is read off the card.
//
// Then it runs itself again, nested, which takes low banks of its own, and
// its own are as they were after; and the test sends it bytes on the UART's
// RS232 port while it reads files into low banks, which it reads into low
// banks: the IRQs that interrupt the copier (the UART's, the Video Board's)
// are counted at the IRQ vector's stub, and some must have.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalLowBanks(STestKernal* psKernal)
{
	STestKernalStatus	sStatus;
	STestLowInterrupts	sInterrupts;
	uint64				uiStarted;
	void*				pvNamed;
	size				uiNamed;

	if (!TestKernalCopyBlankCard(TEST_HCP65_LOW_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_LOW_PATH, TEST_HCP65_LOW_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER))
	{
		AssertTrue(false);
		return;
	}
	if (!TestKernalBootLarge(psKernal, TEST_HCP65_LOW_PATH, &uiStarted, &sStatus, TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_LOW_MACHINE, true, &sInterrupts))
	{
		AssertTrue(false);
		return;
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertInt(TEST_HCP65_LOW_UART_BYTES, sInterrupts.uiSent);
	AssertTrue(sInterrupts.uiFromCopier > 0);
	if (getenv("TEST_HCP65_VERBOSE"))
	{
		printf("low banks: %u IRQs from user mode, %u of them from the copier\n", (unsigned int)sInterrupts.uiFromUser, (unsigned int)sInterrupts.uiFromCopier);
		fflush(stdout);
	}

	pvNamed = NULL;
	uiNamed = 0;
	AssertTrue(FatGetFileFromImage(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_LOW_NAMED, &pvNamed, &uiNamed));
	AssertSize(4, uiNamed);
	if (pvNamed)
	{
		AssertMemory("Low\n", pvNamed, 4);
		free(pvNamed);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The Sound Board's and the Graphics Board's paths from low banks, on the
// Boards machine (Machines/LowBoards.xml: three Memory Boards, window 0
// among them, a Video Board, a Graphics Board and a Sound Board).
// lowbanks.exe, run as \lowbanks.exe with argument 2, does all it does on
// the Large machine, then copies the same samples to the Sound Board's RAM
// A from other memory and to its RAM B from low banks, across a bank's end,
// and draws an image from each scaled and mirrored, checking they are drawn
// the same.  The test checks the samples in both RAMs, and that the
// Graphics Board did the drawing.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalLowBoards(STestKernal* psKernal)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65Audio*			pcAudio;
	CHCP65GraphicsBoard*	pcGraphics;
	STestKernalStatus		sStatus;
	uint32					uiStatus;
	uint32					ui;
	uint8*					puiRAMA;
	uint8*					puiRAMB;
	bool					bSame;
	int						i;

	if (!TestKernalCopyBlankCard(TEST_HCP65_LOW_BOARDS_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_LOW_BOARDS_IMAGE, TEST_HCP65_LOW_PATH, TEST_HCP65_LOW_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_LOW_BOARDS_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_LOW_BOARDS_IMAGE, TEST_HCP65_GRAPHICS_DRIVER_PATH, TEST_HCP65_GRAPHICS_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_LOW_BOARDS_IMAGE, TEST_HCP65_SOUND_DRIVER_PATH, TEST_HCP65_SOUND_DRIVER))
	{
		AssertTrue(false);
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_LOW_BOARDS_IMAGE, TEST_HCP65_LOW_PATH, TEST_HCP65_LOW_RUN_BOARDS, &uiStatus);
	cHCP65.Init(TEST_HCP65_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_LOW_BOARDS_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_LOW_BOARDS_SD, HCP65_SD_NAME);
	pcGraphics = (CHCP65GraphicsBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_LOW_BOARDS_GRAPHICS, HCP65_GRAPHICS_NAME);
	pcAudio = (CHCP65Audio*)TestKernalBoard(&cMainboard, TEST_HCP65_LOW_BOARDS_SOUND, HCP65_AUDIO_NAME);
	TestKernalStart(&cHCP65, psKernal);
	memset(&sStatus, 0, sizeof(STestKernalStatus));
	for (i = 0; i < TEST_HCP65_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_HCP65_RUN_CYCLES);
		TestKernalReadStatus(cHCP65.GetMPURAM(), uiStatus, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertInt(TEST_HCP65_LARGE_MAIN_BANKS, sStatus.uiMainBanks);

	//The same samples in both RAMs (LowBanksTest.cpp's Pattern), and the scaled images were the Graphics Board's.  So
	//were the plain copies, as the machine has no Blitter Board: the scaled blits, the fills and the copy in the program's
	//memory are about 105,000 bytes, and the blits' and the text's plain copies as many again and half.
	AssertTrue(pcGraphics->NumBytesCopied() > 200000);
	puiRAMA = pcAudio->GetRAMA() + TEST_HCP65_LOW_SAMPLES;
	puiRAMB = pcAudio->GetRAMB() + TEST_HCP65_LOW_SAMPLES;
	bSame = true;
	for (ui = 0; ui < TEST_HCP65_LOW_SAMPLES_SIZE; ui++)
	{
		bSame &= (puiRAMA[ui] == (uint8)((ui * 7) + (ui >> 8))) && (puiRAMB[ui] == puiRAMA[ui]);
	}
	AssertTrue(bSame);

	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The line of szFile that has szText on it (from 1), 0 if none has.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalFindSourceLine(const char* szFile, const char* szText)
{
	FILE*	pFile;
	char	szLine[1024];
	uint32	uiLine;

	pFile = fopen(szFile, "r");
	if (!pFile)
	{
		return 0;
	}
	for (uiLine = 1; fgets(szLine, sizeof(szLine), pFile); uiLine++)
	{
		if (strstr(szLine, szText))
		{
			fclose(pFile);
			return uiLine;
		}
	}
	fclose(pFile);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Where the code of line uiLine of the program's file that ends with
// szName starts (the first place, if it is in more than one), 0 if the
// line table hasn't it.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalLineAddress(CAsmLineTable* pcLines, const char* szName, uint32 uiLine)
{
	CArrayUint32	auiAddresses;
	const char*		szFile;
	size			ui;
	size			uiLength;
	uint32			uiAddress;

	uiAddress = 0;
	for (ui = 0; ui < pcLines->NumFiles(); ui++)
	{
		szFile = pcLines->GetFile(ui);
		uiLength = strlen(szFile);
		if ((uiLength >= strlen(szName)) && (strcmp(&szFile[uiLength - strlen(szName)], szName) == 0))
		{
			auiAddresses.Init();
			if ((pcLines->FindLineAddresses(szFile, uiLine, &auiAddresses) == uiLine) && (auiAddresses.NumElements() > 0))
			{
				uiAddress = auiAddresses.GetValue(0);
			}
			auiAddresses.Kill();
			break;
		}
	}
	return uiAddress;
}


//////////////////////////////////////////////////////////////////////////
//
// Ticks the server and polls the client until it has stopped once more,
// going on past the stops for a process started or a driver loaded.
// False if it didn't stop.
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalDebugWait(CDebugServer* pcServer, CDebugClient* pcClient)
{
	size	uiStops;
	int		i;

	uiStops = pcClient->NumStops() + 1;
	for (i = 0; i < TEST_HCP65_MAX_RUNS; i++)
	{
		pcServer->Tick(TEST_HCP65_RUN_CYCLES);
		pcClient->Poll(1);
		if (pcClient->NumStops() < uiStops)
		{
			continue;
		}
		if ((pcClient->GetStopReason() != DS_Process) && (pcClient->GetStopReason() != DS_Module))
		{
			return true;
		}
		uiStops = pcClient->NumStops() + 1;
		pcClient->Continue();
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Writes the profile's call tree under uiNode, a line a node (its depth,
// cycles with its callees', calls, own cycles and function), leaving out
// what is less than ulliLeast cycles.
//
//////////////////////////////////////////////////////////////////////////
void TestKernalWriteProfileTree(FILE* pFile, CAsmProfile* pcProfile, uint32 uiNode, int iDepth, uint64 ulliLeast)
{
	SAsmCallTreeNode*	psNode;
	int32				iChild;

	psNode = pcProfile->GetTreeNode(uiNode);
	if ((uiNode != ASM_TREE_ROOT) && (psNode->ulliCycles < ulliLeast))
	{
		return;
	}
	if (uiNode != ASM_TREE_ROOT)
	{
		fprintf(pFile, "%*s%llu cycles, %llu calls, own %llu: %s\n", iDepth * 2, "", (unsigned long long)psNode->ulliCycles, (unsigned long long)psNode->ulliCalls,
			(unsigned long long)psNode->ulliOwnCycles, pcProfile->GetTreeLabel(psNode->uiLabel));
	}
	for (iChild = psNode->iFirstChild; iChild >= 0; iChild = pcProfile->GetTreeNode((uint32)iChild)->iNext)
	{
		TestKernalWriteProfileTree(pFile, pcProfile, (uint32)iChild, iDepth + 1, ulliLeast);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A debugger and the kernal's copier: the kernal tells the emulator the
// copier's process ID (HCP65_DEBUG_COPIER), which isn't a process.
// lowbanks.exe, run with argument 8 on the Large machine's boards through a
// debug server, as the IDE runs a program, writes files from low banks (the
// copier runs) with a user mode breakpoint for any process at the copier's
// code: it doesn't stop there, but at the breakpoint on the line marked to
// be stepped over, a call whose result is copied into low banks.  Stepping
// over that line (as F10 does) stops at the next line, in the program.
// Then, stopped in KernalEnterUser for the next copy, stepping an
// instruction at a time goes from its RTI through the whole copier to the
// kernal's COP vector, never stopping in it.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalLowDebug(STestKernal* psKernal)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65DebugTarget		cTarget;
	CSharedMemoryChannel	cServerChannel;
	CSharedMemoryChannel	cClientChannel;
	CDebugServer			cServer;
	CDebugClient			cClient;
	CAsmDebugInfo			cProgram;
	CArrayUint32			auiRanges;
	SDebugRange				asRanges[8];
	SAsmLineEntry*			psLine;
	STestKernalStatus		sStatus;
	uint32					uiStatus;
	uint32					uiOverLine;
	uint32					uiIntoLine;
	uint32					uiOver;
	uint32					uiInto;
	uint32					uiEnterUser;
	uint32					uiUser;
	uint32					uiKernel;
	uint32					uiProcess;
	size					ui;
	int						i;

	if (!TestKernalCopyBlankCard(TEST_HCP65_LOW_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_LOW_PATH, TEST_HCP65_LOW_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER))
	{
		AssertTrue(false);
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_LOW_PATH, TEST_HCP65_LOW_RUN_DEBUG, &uiStatus);
	cProgram.Init();
	AssertTrue(cProgram.ReadFile(TEST_HCP65_LOW_DEBUG_FILE));
	uiOverLine = TestKernalFindSourceLine(TEST_HCP65_LOW_SOURCE, TEST_HCP65_LOW_STEP_OVER);
	uiIntoLine = TestKernalFindSourceLine(TEST_HCP65_LOW_SOURCE, TEST_HCP65_LOW_STEP_INTO);
	uiOver = TestKernalLineAddress(cProgram.GetLines(), "LowBanksTest.cpp", uiOverLine);
	uiInto = TestKernalLineAddress(cProgram.GetLines(), "LowBanksTest.cpp", uiIntoLine);
	uiEnterUser = psKernal->uiEnterUser;
	AssertTrue((uiOver != 0) && (uiInto != 0) && (uiEnterUser != 0));
	auiRanges.Init();
	AssertTrue(cProgram.GetLines()->FindLineRanges(uiOver, &auiRanges));

	cHCP65.Init(TEST_HCP65_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_LOW_MACHINE))
	{
		auiRanges.Kill();
		cProgram.Kill();
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_LARGE_SD_SOCKET, HCP65_SD_NAME);
	TestKernalStart(&cHCP65, psKernal);
	cTarget.Init(&cHCP65);
	cServerChannel.Init();
	cClientChannel.Init();
	AssertTrue(TestHCP65ConnectChannel(&cServerChannel, &cClientChannel, "TestHCP65KernalLowDebug"));
	cServer.Init(&cServerChannel, &cTarget);
	cClient.Init(&cClientChannel);
	AssertTrue(cClient.Hello());
	AssertTrue(TestKernalDebugWait(&cServer, &cClient));
	AssertInt(DS_Start, cClient.GetStopReason());
	AssertTrue(cClient.FindBreakpointSpace("User", &uiUser));
	AssertTrue(cClient.FindBreakpointSpace("Kernel", &uiKernel));

	//Past the copier's code (it runs for the files written from low banks before) to the line.
	AssertTrue(cClient.AddBreakpoint(TEST_HCP65_COPIER_CODE, true, uiUser));
	AssertTrue(cClient.AddBreakpoint(uiOver, true, uiUser));
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalDebugWait(&cServer, &cClient));
	AssertInt(DS_Breakpoint, cClient.GetStopReason());
	AssertIntHex(uiOver, cClient.GetStopAddress());
	uiProcess = cClient.GetStopProcess();
	AssertTrue(uiProcess != TEST_HCP65_COPIER_PROCESS);
	AssertTrue(cClient.RemoveBreakpoint(uiOver, uiUser));

	//Over it: to the next line's code, in the program.
	for (ui = 0; (ui < auiRanges.NumElements() / 2) && (ui < 8); ui++)
	{
		asRanges[ui].uiStart = auiRanges.GetValue(ui * 2);
		asRanges[ui].uiEnd = auiRanges.GetValue(ui * 2 + 1);
	}
	AssertTrue(cClient.StepRange(asRanges, ui, true));
	AssertTrue(TestKernalDebugWait(&cServer, &cClient));
	AssertInt(DS_Step, cClient.GetStopReason());
	AssertInt(uiProcess, cClient.GetStopProcess());
	AssertFalse(cHCP65.IsKernelMode());
	psLine = cProgram.GetLines()->FindLine(cClient.GetStopAddress());
	AssertTrue(psLine != NULL);
	if (psLine)
	{
		AssertTrue(psLine->uiLine > uiOverLine);
	}

	//Into the next copy, an instruction at a time from KernalEnterUser: its RTI goes through the copier, to the COP
	//vector's stub.
	AssertTrue(cClient.AddBreakpoint(uiEnterUser, true, uiKernel));
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalDebugWait(&cServer, &cClient));
	AssertInt(DS_Breakpoint, cClient.GetStopReason());
	AssertIntHex(uiEnterUser, cClient.GetStopAddress());
	AssertTrue(cClient.RemoveBreakpoint(uiEnterUser, uiKernel));
	for (i = 0; (i < 2000) && cHCP65.IsKernelMode() && (cHCP65.GetMPU()->GetProgramAddress() != TEST_HCP65_COP_ENTRY); i++)
	{
		AssertTrue(cClient.Step(1));
		AssertTrue(TestKernalDebugWait(&cServer, &cClient));
		AssertInt(DS_Step, cClient.GetStopReason());
	}
	AssertTrue(cHCP65.IsKernelMode());
	AssertIntHex(TEST_HCP65_COP_ENTRY, cHCP65.GetMPU()->GetProgramAddress());
	AssertIntHex(TEST_HCP65_COPIER_PROCESS, cHCP65.GetProcessID());

	//On to the end.
	AssertTrue(cClient.RemoveBreakpoint(TEST_HCP65_COPIER_CODE, uiUser));
	AssertTrue(cClient.Continue());
	for (i = 0; i < TEST_HCP65_MAX_RUNS; i++)
	{
		cServer.Tick(TEST_HCP65_RUN_CYCLES);
		cClient.Poll(1);
		if (cClient.IsStopped())
		{
			cClient.Continue();
		}
		TestKernalReadStatus(cHCP65.GetMPURAM(), uiStatus, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(0, sStatus.uiExitCode);

	cClient.Kill();
	cServer.Kill();
	cClientChannel.Kill();
	cServerChannel.Kill();
	cTarget.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
	auiRanges.Kill();
	cProgram.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The call tree's node for szLabel's calls, if there is one node for it,
// or -1.
//
//////////////////////////////////////////////////////////////////////////
static int32 TestKernalProfileNode(CAsmProfile* pcProfile, const char* szLabel)
{
	SAsmCallTreeNode*	psNode;
	int32				iFound;
	size				ui;

	iFound = -1;
	for (ui = 1; ui < pcProfile->NumTreeNodes(); ui++)
	{
		psNode = pcProfile->GetTreeNode((uint32)ui);
		if (strcmp(pcProfile->GetTreeLabel(psNode->uiLabel), szLabel) == 0)
		{
			if (iFound >= 0)
			{
				return -1;
			}
			iFound = (int32)ui;
		}
	}
	return iFound;
}


//////////////////////////////////////////////////////////////////////////
//
// A profiled run under the kernal (HCP65-IDE's NextIDEWork.txt item 17
// step 3), as the IDE's Profile command runs one: print.exe, run with
// argument 5 on the Print machine through a debug server, is counted in
// its own process from when it starts (its DS_Process stop), its functions
// and lines from its map and its line table.  Its counts come when it
// ends, and made into a profile they are its
// work's, whose calls are known: PrintProfileFib's 177 (recursive, one
// node of the call tree) and PrintProfileLeaf's 50, both under
// PrintProfileWork, called once by main.  Kernal calls aren't counted: the
// run's cycles are fewer than the machine's, and every node's are its own
// and its children's.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalProfile(STestKernal* psKernal)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CTestKernalProfiler		cProfiler;
	CAsmProfile*			pcProfile;
	SAsmFunctionProfile*	psFunction;
	SAsmCallTreeNode*		psNode;
	SAsmCallTreeNode*		psChild;
	STestKernalStatus		sStatus;
	uint32					uiStatus;
	uint64					ulliChildren;
	int32					iWork;
	int32					iChild;
	size					ui;
	int						i;

	if (!TestKernalCopyBlankCard(TEST_HCP65_PRINT_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_PRINT_PATH, TEST_HCP65_PRINT_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER))
	{
		AssertTrue(false);
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_PRINT_PATH, TEST_HCP65_PROFILE_ARGUMENT, &uiStatus);

	cHCP65.Init(TEST_HCP65_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_PRINT_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_LARGE_SD_SOCKET, HCP65_SD_NAME);
	TestKernalStart(&cHCP65, psKernal);

	//On to print.exe's start: counted in its process from there.  Then on to the end of the boot.
	cProfiler.Init(&cHCP65, TEST_HCP65_PROFILE_DEBUG, TEST_HCP65_PROFILE_MAP, "TestHCP65KernalProfile", TEST_HCP65_PRINT_PATH);
	for (i = 0; i < TEST_HCP65_MAX_RUNS; i++)
	{
		cProfiler.Tick(TEST_HCP65_RUN_CYCLES);
		TestKernalReadStatus(cHCP65.GetMPURAM(), uiStatus, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	//Its counts came when it ended.
	AssertTrue(cProfiler.Counts());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_HCP65_PROFILE_ARGUMENT, sStatus.uiExitCode);
	AssertTrue(cProfiler.NumCountedCycles() > 0);
	AssertTrue(cProfiler.NumCountedCycles() < cHCP65.GetMPU()->NumCycles());
	pcProfile = cProfiler.GetProfile();

	psFunction = pcProfile->Get("_main");
	AssertNotNull(psFunction);
	if (psFunction)
	{
		AssertLong(1, psFunction->ulliCalls);
	}
	psFunction = pcProfile->Get("_PrintProfileWork__Fv");
	AssertNotNull(psFunction);
	if (psFunction)
	{
		AssertLong(1, psFunction->ulliCalls);
		AssertFalse(psFunction->bRecursive);
	}
	psFunction = pcProfile->Get("_PrintProfileFib__Fi");
	AssertNotNull(psFunction);
	if (psFunction)
	{
		AssertLong(177, psFunction->ulliCalls);
		AssertTrue(psFunction->bRecursive);
	}
	psFunction = pcProfile->Get("_PrintProfileLeaf__Fi");
	AssertNotNull(psFunction);
	if (psFunction)
	{
		AssertLong(50, psFunction->ulliCalls);
	}

	//The tree: Work's node has Fib's (its recursion folded in) and Leaf's under it.
	iWork = TestKernalProfileNode(pcProfile, "_PrintProfileWork__Fv");
	AssertTrue(iWork > 0);
	if (iWork > 0)
	{
		iChild = pcProfile->FindTreeChild((uint32)iWork, "_PrintProfileFib__Fi");
		AssertTrue(iChild > 0);
		AssertLong(177, (iChild > 0) ? pcProfile->GetTreeNode((uint32)iChild)->ulliCalls : 0);
		AssertInt(-1, (iChild > 0) ? pcProfile->FindTreeChild((uint32)iChild, "_PrintProfileFib__Fi") : 0);
		iChild = pcProfile->FindTreeChild((uint32)iWork, "_PrintProfileLeaf__Fi");
		AssertTrue(iChild > 0);
		AssertLong(50, (iChild > 0) ? pcProfile->GetTreeNode((uint32)iChild)->ulliCalls : 0);
	}
	for (ui = 1; ui < pcProfile->NumTreeNodes(); ui++)
	{
		psNode = pcProfile->GetTreeNode((uint32)ui);
		ulliChildren = 0;
		for (iChild = psNode->iFirstChild; iChild >= 0; iChild = psChild->iNext)
		{
			psChild = pcProfile->GetTreeNode((uint32)iChild);
			ulliChildren += psChild->ulliCycles;
		}
		AssertLong(psNode->ulliOwnCycles + ulliChildren, psNode->ulliCycles);
	}

	cProfiler.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A pointer of a process's, at uiAddress in its memory as user mode sees
// it now: 4 bytes, a 24 bit address.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalUserPointer(CHCP65* pcHCP65, uint32 uiAddress)
{
	uint32	uiPointer;
	uint8*	puiByte;
	int		i;

	uiPointer = 0;
	for (i = 0; i < 3; i++)
	{
		puiByte = pcHCP65->MemoryAt(uiAddress + (uint32)i, false);
		uiPointer |= puiByte ? ((uint32)*puiByte << (i * 8)) : 0;
	}
	return uiPointer;
}


//////////////////////////////////////////////////////////////////////////
//
// Data breakpoints on physical memory (decided 2026-12-04): a program's
// data breakpoint is watched at the physical address its remap page gives,
// so every write there stops, whoever makes it.  lowbanks.exe, run with
// argument 8 on the Large machine's boards through a debug server, stops at
// the line TestHCP65KernalLowDebug steps over, having said where its call's
// result in low banks and a buffer in other memory are.  A data breakpoint
// for the program on the result's bytes, across a low bank's end, stops
// when the kernal's copier writes them: not in the copier, but in kernel
// mode once the kernal has set the program's process again.  Then one on
// the buffer stops when the program clears it (in user mode, as ever), and
// again when the kernal copies a file read into it from the file's cluster
// buffer (in kernel mode: a kernel mode data breakpoint on the same
// physical byte is the processor's own watch, which it stops for first).  A
// kernel mode data breakpoint on the SD Card Board's Read Start register
// stops when the kernal starts the next block read; one where its DMA
// writes (CHCP65SDCard::GetDMAAddress) stops when the DMA writes it: no
// instruction wrote it.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalLowWatch(STestKernal* psKernal)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65DebugTarget		cTarget;
	CSharedMemoryChannel	cServerChannel;
	CSharedMemoryChannel	cClientChannel;
	CDebugServer			cServer;
	CDebugClient			cClient;
	CAsmDebugInfo			cProgram;
	SAsmDebugGlobal*		psInfoGlobal;
	SAsmDebugGlobal*		psReadGlobal;
	SDebugBreakpoint		sInfoWatch;
	SDebugBreakpoint		sReadWatch;
	SDebugBreakpoint		sKernelWatch;
	SDebugBreakpoint		sStartWatch;
	SDebugBreakpoint		sDMAWatch;
	uint32					uiDMA;
	int						iSlot;
	STestKernalStatus		sStatus;
	uint32					uiStatus;
	uint32					uiOverLine;
	uint32					uiOver;
	uint32					uiUser;
	uint32					uiKernel;
	uint32					uiProcess;
	uint32					uiInfo;
	uint32					uiRead;
	uint32					uiPhysical;
	int						i;

	if (!TestKernalCopyBlankCard(TEST_HCP65_LOW_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_LOW_PATH, TEST_HCP65_LOW_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER))
	{
		AssertTrue(false);
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_LOW_PATH, TEST_HCP65_LOW_RUN_DEBUG, &uiStatus);
	cProgram.Init();
	AssertTrue(cProgram.ReadFile(TEST_HCP65_LOW_DEBUG_FILE));
	uiOverLine = TestKernalFindSourceLine(TEST_HCP65_LOW_SOURCE, TEST_HCP65_LOW_STEP_OVER);
	uiOver = TestKernalLineAddress(cProgram.GetLines(), "LowBanksTest.cpp", uiOverLine);
	psInfoGlobal = cProgram.GetRecords()->FindGlobal(TEST_HCP65_LOW_WATCHED_INFO, NULL);
	psReadGlobal = cProgram.GetRecords()->FindGlobal(TEST_HCP65_LOW_WATCHED_READ, NULL);
	if ((uiOver == 0) || !psInfoGlobal || !psReadGlobal)
	{
		AssertTrue(false);
		cProgram.Kill();
		return;
	}

	cHCP65.Init(TEST_HCP65_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_LOW_MACHINE))
	{
		cProgram.Kill();
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_LARGE_SD_SOCKET, HCP65_SD_NAME);
	TestKernalStart(&cHCP65, psKernal);
	cTarget.Init(&cHCP65);
	cServerChannel.Init();
	cClientChannel.Init();
	AssertTrue(TestHCP65ConnectChannel(&cServerChannel, &cClientChannel, "TestHCP65KernalLowWatch"));
	cServer.Init(&cServerChannel, &cTarget);
	cClient.Init(&cClientChannel);
	AssertTrue(cClient.Hello());
	AssertTrue(TestKernalDebugWait(&cServer, &cClient));
	AssertInt(DS_Start, cClient.GetStopReason());
	AssertTrue(cClient.FindBreakpointSpace("User", &uiUser));
	AssertTrue(cClient.FindBreakpointSpace("Kernel", &uiKernel));

	//To the line, where the program has said where the result and the buffer are: the result in two low banks, the
	//buffer in other memory.
	AssertTrue(cClient.AddBreakpoint(uiOver, true, uiUser));
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalDebugWait(&cServer, &cClient));
	AssertInt(DS_Breakpoint, cClient.GetStopReason());
	AssertIntHex(uiOver, cClient.GetStopAddress());
	AssertTrue(cClient.RemoveBreakpoint(uiOver, uiUser));
	uiProcess = cClient.GetStopProcess();
	uiInfo = TestKernalUserPointer(&cHCP65, psInfoGlobal->sPlace.uiOffset) + TEST_HCP65_LOW_WATCH_INFO;
	uiRead = TestKernalUserPointer(&cHCP65, psReadGlobal->sPlace.uiOffset) + TEST_HCP65_LOW_WATCH_READ;
	AssertTrue((cHCP65.ProcessUserAddress((uint8)uiProcess, uiInfo) >> 16) < TEST_HCP65_LOW_BANK_END);
	AssertTrue((cHCP65.ProcessUserAddress((uint8)uiProcess, uiInfo + TEST_HCP65_LOW_WATCH_BYTES - 1) >> 16) < TEST_HCP65_LOW_BANK_END);
	AssertTrue((uiInfo >> 16) != ((uiInfo + TEST_HCP65_LOW_WATCH_BYTES - 1) >> 16));
	uiPhysical = cHCP65.ProcessUserAddress((uint8)uiProcess, uiRead);
	AssertTrue((uiPhysical >> 16) >= TEST_HCP65_LOW_BANK_END);

	//The result, written by the copier: it stops after, in kernel mode with the program's process set again.
	sInfoWatch.Init(uiInfo, true, uiUser, uiProcess, DBK_Write, TEST_HCP65_LOW_WATCH_BYTES);
	AssertTrue(cClient.ChangeBreakpoint(DM_AddBreakpoint, &sInfoWatch));
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalDebugWait(&cServer, &cClient));
	AssertInt(DS_DataBreakpoint, cClient.GetStopReason());
	AssertIntHex(uiInfo, cClient.GetStopDataBreakpoint());
	AssertIntHex(uiInfo, cClient.GetStopDataAddress());
	AssertTrue(cClient.IsStopDataWrite());
	AssertTrue(cHCP65.IsKernelMode());
	AssertIntHex(uiProcess, (uint32)cHCP65.GetProcessID());
	AssertIntHex(uiProcess, cClient.GetStopUserProcess());
	AssertFalse(cHCP65.GetMPU()->IsAtWatch());
	AssertTrue(cClient.ChangeBreakpoint(DM_RemoveBreakpoint, &sInfoWatch));

	//The buffer: the program clearing it stops in user mode; the file read into it stops when the DMA writes it.
	sReadWatch.Init(uiRead, true, uiUser, uiProcess, DBK_Write, 1);
	sKernelWatch.Init(uiPhysical, true, uiKernel, DEBUG_PROCESS_ANY, DBK_Write, 1);
	AssertTrue(cClient.ChangeBreakpoint(DM_AddBreakpoint, &sReadWatch));
	AssertTrue(cClient.ChangeBreakpoint(DM_AddBreakpoint, &sKernelWatch));
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalDebugWait(&cServer, &cClient));
	AssertInt(DS_DataBreakpoint, cClient.GetStopReason());
	AssertIntHex(uiRead, cClient.GetStopDataBreakpoint());
	AssertFalse(cHCP65.IsKernelMode());
	AssertInt(uiProcess, cClient.GetStopProcess());
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalDebugWait(&cServer, &cClient));
	AssertInt(DS_DataBreakpoint, cClient.GetStopReason());
	AssertIntHex(uiPhysical, cClient.GetStopDataBreakpoint());
	AssertTrue(cHCP65.IsKernelMode());
	AssertTrue(cHCP65.GetMPU()->IsAtWatch());
	AssertTrue(cClient.ChangeBreakpoint(DM_RemoveBreakpoint, &sKernelWatch));
	AssertTrue(cClient.ChangeBreakpoint(DM_RemoveBreakpoint, &sReadWatch));

	//The next block read: where its DMA writes, written by no instruction.
	for (iSlot = 0; (iSlot < HCP65_NUM_DEVICE_SLOTS) && (cHCP65.GetDevice(iSlot) != pcSDCard); iSlot++)
	{
	}
	AssertTrue((iSlot > HCP65_MEMORY_CHANNEL_SLOT) && (iSlot <= 7));
	sStartWatch.Init(0x100000 | ((uint32)iSlot * HCP65_SMALL_SLOT_SIZE) | HCP65_SD_REGISTERS | HCP65_SD_READ_START, true, uiKernel, DEBUG_PROCESS_ANY, DBK_Write, 1);
	AssertTrue(cClient.ChangeBreakpoint(DM_AddBreakpoint, &sStartWatch));
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalDebugWait(&cServer, &cClient));
	AssertInt(DS_DataBreakpoint, cClient.GetStopReason());
	AssertIntHex(sStartWatch.uiAddress, cClient.GetStopDataBreakpoint());
	AssertTrue(cClient.ChangeBreakpoint(DM_RemoveBreakpoint, &sStartWatch));
	uiDMA = pcSDCard->GetDMAAddress() + TEST_HCP65_LOW_DMA_WATCH;
	AssertTrue(uiDMA >= 0x200000);
	sDMAWatch.Init(uiDMA, true, uiKernel, DEBUG_PROCESS_ANY, DBK_Write, 1);
	AssertTrue(cClient.ChangeBreakpoint(DM_AddBreakpoint, &sDMAWatch));
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalDebugWait(&cServer, &cClient));
	AssertInt(DS_DataBreakpoint, cClient.GetStopReason());
	AssertIntHex(uiDMA, cClient.GetStopDataBreakpoint());
	AssertIntHex(uiDMA, cClient.GetStopDataAddress());
	AssertTrue(cHCP65.IsKernelMode());
	AssertFalse(cHCP65.GetMPU()->IsAtWatch());
	AssertTrue(cHCP65.GetPhysicalWatchHit() != NULL);
	AssertTrue(cClient.ChangeBreakpoint(DM_RemoveBreakpoint, &sDMAWatch));

	//On to the end.
	AssertTrue(cClient.Continue());
	for (i = 0; i < TEST_HCP65_MAX_RUNS; i++)
	{
		cServer.Tick(TEST_HCP65_RUN_CYCLES);
		cClient.Poll(1);
		if (cClient.IsStopped())
		{
			cClient.Continue();
		}
		TestKernalReadStatus(cHCP65.GetMPURAM(), uiStatus, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(0, sStatus.uiExitCode);
	AssertSize(0, cClient.NumErrors());

	cClient.Kill();
	cServer.Kill();
	cClientChannel.Kill();
	cServerChannel.Kill();
	cTarget.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
	cProgram.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// What the copier costs: lowbanks.exe, run with argument 16 on the Large
// machine's boards once its heap is in low banks, makes a small call whose
// result is written into other memory a hundred times, then the same into
// low banks, then reads a file 32KB at a time into other memory twenty
// times, then the same into low banks.  The test stops at the lines that
// start each phase and the one after the last (a user breakpoint on each)
// and counts the cycles between.  It prints them with TEST_HCP65_VERBOSE.
// The low banks' must cost more, and not a lot more for the reads, which
// the card's time is most of.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalLowCost(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CAsmDebugInfo		cProgram;
	STestKernalStatus	sStatus;
	char				szMark[64];
	uint32				auiMarks[TEST_HCP65_LOW_COST_PHASES + 1];
	uint64				auiCycles[TEST_HCP65_LOW_COST_PHASES + 1];
	uint64				auiPhase[TEST_HCP65_LOW_COST_PHASES];
	uint32				uiStatus;
	uint32				uiAddress;
	int					i;
	int					j;

	if (!TestKernalCopyBlankCard(TEST_HCP65_LOW_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_LOW_PATH, TEST_HCP65_LOW_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER))
	{
		AssertTrue(false);
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_LOW_CARD_IMAGE, TEST_HCP65_LOW_PATH, TEST_HCP65_LOW_RUN_COST, &uiStatus);
	cProgram.Init();
	AssertTrue(cProgram.ReadFile(TEST_HCP65_LOW_DEBUG_FILE));
	for (i = 0; i <= TEST_HCP65_LOW_COST_PHASES; i++)
	{
		snprintf(szMark, sizeof(szMark), TEST_HCP65_LOW_COST_MARK "%d", i);
		auiMarks[i] = TestKernalLineAddress(cProgram.GetLines(), "LowBanksTest.cpp", TestKernalFindSourceLine(TEST_HCP65_LOW_SOURCE, szMark));
		AssertTrue(auiMarks[i] != 0);
		auiCycles[i] = 0;
	}
	cProgram.Kill();

	cHCP65.Init(TEST_HCP65_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_LOW_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_LARGE_SD_SOCKET, HCP65_SD_NAME);
	TestKernalStart(&cHCP65, psKernal);
	for (i = 0; i <= TEST_HCP65_LOW_COST_PHASES; i++)
	{
		cHCP65.GetModeBreakpoints(false)->Add(auiMarks[i], true);
	}
	memset(&sStatus, 0, sizeof(STestKernalStatus));
	for (i = 0; i < TEST_HCP65_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_HCP65_RUN_CYCLES);
		if (cHCP65.IsAtBreakpoint())
		{
			uiAddress = cHCP65.GetMPU()->GetProgramAddress();
			for (j = 0; j <= TEST_HCP65_LOW_COST_PHASES; j++)
			{
				if ((uiAddress == auiMarks[j]) && (auiCycles[j] == 0))
				{
					auiCycles[j] = cHCP65.NumCycles();
				}
			}
			continue;
		}
		TestKernalReadStatus(cHCP65.GetMPURAM(), uiStatus, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(0, sStatus.uiExitCode);

	for (i = 0; i < TEST_HCP65_LOW_COST_PHASES; i++)
	{
		AssertTrue((auiCycles[i] != 0) && (auiCycles[i + 1] > auiCycles[i]));
		auiPhase[i] = auiCycles[i + 1] - auiCycles[i];
	}
	AssertTrue(auiPhase[1] > auiPhase[0]);
	AssertTrue(auiPhase[3] > auiPhase[2]);
	AssertTrue(auiPhase[3] < 2 * auiPhase[2]);
	if (getenv("TEST_HCP65_VERBOSE"))
	{
		printf("low banks' cost: a call's result into other memory %u cycles, into low banks %u; a 32KB read into other memory %u, into low banks %u\n",
			(unsigned int)(auiPhase[0] / TEST_HCP65_LOW_COST_CALLS), (unsigned int)(auiPhase[1] / TEST_HCP65_LOW_COST_CALLS),
			(unsigned int)(auiPhase[2] / TEST_HCP65_LOW_COST_READS), (unsigned int)(auiPhase[3] / TEST_HCP65_LOW_COST_READS));
		fflush(stdout);
	}

	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Boots the Print machine (the Large machine's boards) with szStartUp as
// PrintCard.img's STARTUP.TXT, a printer on the UART Board's TTL port
// writing to pfFile, until the start up program has exited.  The debug
// port is watched unless bWatch is false: a failed check's process and
// address go in *psBreak and *puiBreakAddress (DEBUG_PROCESS_ANY and 0 if
// there was none), and a stack overflow stops there too.  The first stack
// overflow the emulator saw goes in *psOverflow if it is given (its
// process 0 if there was none).  It runs at most iMaxRuns of
// TEST_UART_RUN_CYCLES.
//
//////////////////////////////////////////////////////////////////////////
//The threads of a process that stopped at a break (TestKernalBootPrint's psThreads), as the debug target read them from
//the kernal's slot table then.
#define TEST_KERNAL_BREAK_THREADS	16

struct STestKernalBreakThreads
{
	uint32			uiRunning;
	size			uiCount;
	SDebugThread	asThreads[TEST_KERNAL_BREAK_THREADS];
};


//////////////////////////////////////////////////////////////////////////
//
// The break's process's threads, as the debug target reads them.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalTakeBreakThreads(CHCP65* pcHCP65, uint32 uiProcess, STestKernalBreakThreads* psDest)
{
	CHCP65DebugTarget	cTarget;
	size				i;

	cTarget.Init(pcHCP65);
	psDest->uiRunning = cTarget.GetCurrentThread();
	psDest->uiCount = 0;
	for (i = 0; (i < cTarget.NumThreads(uiProcess)) && (i < TEST_KERNAL_BREAK_THREADS); i++)
	{
		if (cTarget.GetThread(uiProcess, i, &psDest->asThreads[psDest->uiCount]))
		{
			psDest->uiCount++;
		}
	}
	cTarget.Kill();
}


static void TestKernalBootPrint(STestKernal* psKernal, const char* szStartUp, FILE* pfFile, STestKernalStatus* psStatus, SDebugProcess* psBreak, uint32* puiBreakAddress, bool bWatch = true, const char* szImage = TEST_HCP65_PRINT_CARD_IMAGE, const char* szMachine = TEST_HCP65_PRINT_MACHINE, uint8* puiBank0 = NULL, const char* szTypeAfter = NULL, const char* szKeys = NULL, SHCP65StackOverflow* psOverflow = NULL, int iMaxRuns = TEST_HCP65_MAX_RUNS, STestKernalBreakThreads* psThreads = NULL, bool bBadAccessBoard = true)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CHCP65UARTBoard*	pcUART;
	CHCP65UARTPrinter	cPrinter;
	int					i;
	char				acPrinted[1024];
	size_t				uiPrinted;

	AssertTrue(FatPutFileOnImage(szImage, TEST_HCP65_STARTUP_PATH, (uint8*)szStartUp, strlen(szStartUp)));
	memset(psStatus, 0, sizeof(STestKernalStatus));
	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, szMachine))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_LARGE_SD_SOCKET, HCP65_SD_NAME);
	pcUART = (CHCP65UARTBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_LARGE_UART_SOCKET, HCP65_UART_NAME);
	cPrinter.Init(pfFile);
	cPrinter.Attach(pcUART->GetTTL());
	psBreak->uiProcess = DEBUG_PROCESS_ANY;
	*puiBreakAddress = 0;
	if (!bBadAccessBoard)
	{
		cHCP65.GetRegisters()->SetBoardPresence(HCP65_ALL_BOARDS & ~HCP65_BOARD_BAD_ACCESS);
	}
	TestKernalStart(&cHCP65, psKernal);
	cHCP65.GetDebugPort()->Watch(bWatch);
	for (i = 0; i < iMaxRuns; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);
		if (cHCP65.GetDebugPort()->TakeBreak(psBreak, puiBreakAddress))
		{
			//Stopped where the kernal told of it, before the process ended: the machine goes on.
			AssertFalse(cHCP65.IsStopped());
			if (psThreads)
			{
				TestKernalTakeBreakThreads(&cHCP65, psBreak->uiProcess, psThreads);
			}
		}
		if (szTypeAfter)
		{
			//szKeys typed on the UART's TTL port, once, when szTypeAfter has been printed.
			fflush(pfFile);
			rewind(pfFile);
			uiPrinted = fread(acPrinted, 1, sizeof(acPrinted) - 1, pfFile);
			acPrinted[uiPrinted] = '\0';
			fseek(pfFile, 0, SEEK_END);
			if (strstr(acPrinted, szTypeAfter))
			{
				pcUART->GetTTL()->HostSend((const uint8*)szKeys, strlen(szKeys));
				szTypeAfter = NULL;
			}
		}
		TestKernalReadStatus(cHCP65.GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, psStatus);
		if (TestKernalIsDone(psStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	if (getenv("TEST_HCP65_VERBOSE"))
	{
		printf("%d runs of %d\n", i, iMaxRuns);
		fflush(stdout);
	}
	//The UART's last characters out of its FIFO and shift register.
	for (i = 0; i < 100; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);
	}
	cPrinter.Kill();
	if (puiBank0)
	{
		memcpy(puiBank0, cHCP65.GetMPURAM(), TEST_HCP65_BANK0_SIZE);
	}
	if (psOverflow && !cHCP65.GetDebugPort()->TakeStackOverflow(psOverflow))
	{
		memset(psOverflow, 0, sizeof(SHCP65StackOverflow));
	}
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// What pfFile has had written to it since it was made.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalReadPrinted(FILE* pfFile, CChars* pszDest)
{
	char	ac[1024];
	size_t	uiRead;

	fflush(pfFile);
	rewind(pfFile);
	uiRead = fread(ac, 1, sizeof(ac) - 1, pfFile);
	ac[uiRead] = '\0';
	pszDest->Set(ac);
}


//////////////////////////////////////////////////////////////////////////
//
// The bytes of the kernal stack from uiBottom (its canary's first) never
// written, in bank 0 as a run left it (fill mode's $CC): how near it came
// to overflowing.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalStackUnused(const uint8* puiBank0, uint32 uiBottom, uint32 uiSize)
{
	uint32	i;

	for (i = TEST_HCP65_STACK_CANARY; i < uiSize; i++)
	{
		if (puiBank0[uiBottom + i] != HCP65_DEBUG_FILL_BYTE)
		{
			break;
		}
	}
	return i - TEST_HCP65_STACK_CANARY;
}


//////////////////////////////////////////////////////////////////////////
//
// Every kernal stack in bank 0 as a run left it (the main one, the file
// stack and each process's) still has its canary (KernalScheduler.cpp's
// gauiKernalStackCanary) and bytes above it never written: nothing ran past
// a kernal stack's bottom, and no interrupt's frame landed on one's canary
// (as a timer NMI's once did).
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalStacksSurvived(uint8* puiBank0)
{
	static const uint8	auiCanary[TEST_HCP65_STACK_CANARY] = { 0x5A, 0xA5, 0x3C, 0xC3, 0x69, 0x96, 0xF0, 0x0F };
	uint32				uiBottom;
	int					iProcess;

	AssertMemory(auiCanary, &puiBank0[TEST_HCP65_MAIN_STACK], TEST_HCP65_STACK_CANARY);
	AssertTrue(TestKernalStackUnused(puiBank0, TEST_HCP65_MAIN_STACK, TEST_HCP65_MAIN_STACK_SIZE) > 0);
	AssertMemory(auiCanary, &puiBank0[TEST_HCP65_FILE_STACK], TEST_HCP65_STACK_CANARY);
	AssertTrue(TestKernalStackUnused(puiBank0, TEST_HCP65_FILE_STACK, TEST_HCP65_FILE_STACK_SIZE) > 0);
	uiBottom = TEST_HCP65_MAIN_STACK;
	for (iProcess = 0xFF; iProcess >= 0xF2; iProcess--)
	{
		if (iProcess != TEST_HCP65_COPIER_PROCESS)
		{
			uiBottom -= TEST_HCP65_STACK_SIZE;
			AssertMemory(auiCanary, &puiBank0[uiBottom], TEST_HCP65_STACK_CANARY);
			AssertTrue(TestKernalStackUnused(puiBank0, uiBottom, TEST_HCP65_STACK_SIZE) > 0);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's scheduler: Programs/MultitaskTest, run as \multi.exe, the
// start up program, starts copies of itself that spin, sleep, leave a child
// behind and write to the console in the background, and checks what the
// program calls say of them; children that write to banks they haven't,
// which the kernal ends, and one that reads one, which it doesn't; shared memory with children; and it waits for
// a key while a child counts, which this types once it says "Key".  It
// exits with the line of the check that failed (0 if none did), leaving a
// spinner running, which the kernal ends.  The console's text (the UART's
// TTL port) has its lines and its shared child's, not the other child's.
// Then it runs again on a machine without the Bad Access board, where such a
// child runs on and exits.
// TEST_HCP65_VERBOSE: how much of each kernal stack was never used.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalMultitask(STestKernal* psKernal)
{
	STestKernalStatus	sStatus;
	SDebugProcess		sBreak;
	FILE*				pfFile;
	CChars				szText;
	uint32				uiBreakAddress;
	uint8*				puiBank0;
	uint32				uiBottom;
	int					iProcess;

	if (!TestKernalCopyBlankCard(TEST_HCP65_MULTI_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_MULTI_CARD_IMAGE, TEST_HCP65_MULTI_PATH, TEST_HCP65_MULTI_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_MULTI_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_MULTI_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!FatPutDiskFileOnImage(TEST_HCP65_MULTI_CARD_IMAGE, TEST_HCP65_FONT_PATH, TEST_HCP65_FONT) ||
		!TestKernalPutTables(TEST_HCP65_MULTI_CARD_IMAGE))
	{
		AssertTrue(false);
		return;
	}
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (!pfFile)
	{
		return;
	}
	puiBank0 = (uint8*)malloc(TEST_HCP65_BANK0_SIZE);
	memset(puiBank0, 0, TEST_HCP65_BANK0_SIZE);
	TestKernalBootPrint(psKernal, TEST_HCP65_MULTI_PATH " 0\r\nconsole uart\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress, true, TEST_HCP65_MULTI_CARD_IMAGE, TEST_HCP65_MULTI_MACHINE, puiBank0, TEST_HCP65_MULTI_KEY_TEXT, "k");
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertInt(DEBUG_PROCESS_ANY, sBreak.uiProcess);
	szText.Init();
	TestKernalReadPrinted(pfFile, &szText);
	AssertString(TEST_HCP65_MULTI_TEXT, szText.Text());
	szText.Kill();
	fclose(pfFile);

	if (getenv("TEST_HCP65_VERBOSE"))
	{
		printf("kernal stack unused: main %u, file %u", (unsigned int)TestKernalStackUnused(puiBank0, TEST_HCP65_MAIN_STACK, TEST_HCP65_MAIN_STACK_SIZE),
			   (unsigned int)TestKernalStackUnused(puiBank0, TEST_HCP65_FILE_STACK, TEST_HCP65_FILE_STACK_SIZE));
		uiBottom = TEST_HCP65_MAIN_STACK;
		for (iProcess = 0xFF; iProcess >= 0xF2; iProcess--)
		{
			if (iProcess != TEST_HCP65_COPIER_PROCESS)
			{
				uiBottom -= TEST_HCP65_STACK_SIZE;
				printf(", $%02X %u", iProcess, (unsigned int)TestKernalStackUnused(puiBank0, uiBottom, TEST_HCP65_STACK_SIZE));
			}
		}
		printf("\n");
		fflush(stdout);
	}
	free(puiBank0);

	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (!pfFile)
	{
		return;
	}
	TestKernalBootPrint(psKernal, TEST_HCP65_MULTI_PATH " " TEST_HCP65_MULTI_NO_BOARD "\r\nconsole uart\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress, true, TEST_HCP65_MULTI_CARD_IMAGE, TEST_HCP65_MULTI_MACHINE, NULL, NULL, NULL, NULL, TEST_HCP65_MAX_RUNS, NULL, false);
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	fclose(pfFile);
}


//////////////////////////////////////////////////////////////////////////
//
// A program's threads: Programs/ThreadsTest, run as \threads.exe, the start
// up program, starts threads, waits for them, lets them go and ends them,
// and runs copies of itself whose threads overflow their stack, run on when
// main returns, are ended with their program, and exit.  It exits with the
// line of the check that failed (0 if none did).  Every kernal stack
// survives it (TestKernalStacksSurvived).
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalThreads(STestKernal* psKernal)
{
	STestKernalStatus	sStatus;
	SDebugProcess		sBreak;
	FILE*				pfFile;
	uint32				uiBreakAddress;
	uint8*				puiBank0;
	SHCP65StackOverflow	sOverflow;
	STestKernalBreakThreads	sThreads;
	SDebugThread*		psThread;
	size				uiRunning;
	size				i;

	if (!TestKernalCopyBlankCard(TEST_HCP65_THREADS_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_THREADS_CARD_IMAGE, TEST_HCP65_THREADS_PATH, TEST_HCP65_THREADS_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false, true) ||
		!TestKernalPutDriver(TEST_HCP65_THREADS_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_THREADS_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!FatPutDiskFileOnImage(TEST_HCP65_THREADS_CARD_IMAGE, TEST_HCP65_FONT_PATH, TEST_HCP65_FONT) ||
		!TestKernalPutTables(TEST_HCP65_THREADS_CARD_IMAGE))
	{
		AssertTrue(false);
		return;
	}
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (!pfFile)
	{
		return;
	}
	puiBank0 = (uint8*)malloc(TEST_HCP65_BANK0_SIZE);
	memset(puiBank0, 0, TEST_HCP65_BANK0_SIZE);
	memset(&sThreads, 0, sizeof(sThreads));
	TestKernalBootPrint(psKernal, TEST_HCP65_THREADS_PATH " 0\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress, true, TEST_HCP65_THREADS_CARD_IMAGE, TEST_HCP65_THREADS_MACHINE, puiBank0, NULL, NULL, &sOverflow, TEST_HCP65_MAX_RUNS, &sThreads);
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	TestKernalStacksSurvived(puiBank0);

	//The overflow child's deep thread (ThreadsTest's THREADS_OVERFLOW): the emulator saw its stack go below its canary
	//(the kernal's HCP65_DEBUG_STACK) as it happened, before the kernal found the canary broken, and the run stopped there
	//as at a failed check, the debug port being watched.  The canary is a thread's, in the rooms above $0200.
	AssertTrue(sOverflow.uiProcess != 0);
	AssertTrue(sOverflow.uiCanary > 0x0200);
	AssertTrue(sOverflow.uiCanary < 0xE000);
	AssertTrue(sOverflow.uiS < sOverflow.uiCanary + HCP65_STACK_CANARY_SIZE);
	AssertInt(sOverflow.uiProcess, sBreak.uiProcess);
	AssertIntHex(sOverflow.uiAddress, uiBreakAddress);

	//Its threads at the stop, read from the kernal's slot table (HCP65_DEBUG_SLOTS): main waiting for the deep thread, a
	//thread sleeping, and the deep one running, the overflowing stack its.  The sleeping one's registers are those it
	//entered the kernal with: native, its S in its stack room, the process its.
	AssertSize(3, sThreads.uiCount);
	uiRunning = 0;
	for (i = 0; i < sThreads.uiCount; i++)
	{
		psThread = &sThreads.asThreads[i];
		AssertIntHex(sBreak.uiProcess, psThread->uiProcess);
		if (psThread->uiState == DTS_Running)
		{
			uiRunning++;
			AssertIntHex(psThread->uiThread, sThreads.uiRunning);
			AssertTrue((sOverflow.uiCanary >= psThread->uiStackLowest) && (sOverflow.uiCanary <= psThread->uiStackHighest));
		}
		else if (psThread->uiThread == psThread->uiProcess)
		{
			AssertInt(DTS_Waiting, psThread->uiState);
			AssertIntHex(0, psThread->uiStackHighest);
		}
		else
		{
			//It sleeps a tick at a time: asleep, or woken and not yet run.
			AssertTrue((psThread->uiState == DTS_Waiting) || (psThread->uiState == DTS_Ready));
			AssertTrue(psThread->uiStackHighest > psThread->uiStackLowest);
			AssertTrue((psThread->auiRegisters[DW65C816R_S] > psThread->uiStackLowest) && (psThread->auiRegisters[DW65C816R_S] <= psThread->uiStackHighest));
			AssertLongLongIntHex(0, psThread->auiRegisters[DW65C816R_E]);
			AssertLongLongIntHex(sBreak.uiProcess, psThread->auiRegisters[HCP65_DEBUG_REGISTER_PROCESS]);
		}
	}
	AssertSize(1, uiRunning);
	free(puiBank0);
	fclose(pfFile);
}


//A CommonLibraries test program the kernal runs in parts (TestKernalSuitePart): TESTSTD.EXE and TESTBASE.EXE.
struct STestKernalSuite
{
	const char*		szName;			//What its lines are printed after, "TESTSTD".
	const char*		szCardImage;
	const char*		szProject;
	const char*		szPath;			//The program on the card, in szFolder.
	const char*		szFolder;		//Its folder on the card, which its inputs go in too.
	const char**	aszLibraries;	//Besides BaseLib; the last is NULL.
	const char*		szMachine;
	const char*		szSource;		//The PC's folder its inputs are in.
	const char**	aszFolders;		//The folders of szSource it reads; the last is NULL.
	const char**	aszFiles;		//And the files.
	int				iParts;
	bool			bPrintAll;		//When it fails, all it printed and not only its failures.
};


//////////////////////////////////////////////////////////////////////////
//
// psSuite's folders and files from the PC onto its card, beside the
// program.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalSuiteInputs(const STestKernalSuite* psSuite)
{
	CFatImage	cImage;
	bool		bInput;
	char		szOnCard[256];
	char		szOnPC[512];
	size		i;

	cImage.Init();
	bInput = cImage.Open(psSuite->szCardImage);
	for (i = 0; bInput && psSuite->aszFolders[i]; i++)
	{
		snprintf(szOnCard, sizeof(szOnCard), "%s\\%s", psSuite->szFolder, psSuite->aszFolders[i]);
		snprintf(szOnPC, sizeof(szOnPC), "%s" _FS_ "%s", psSuite->szSource, psSuite->aszFolders[i]);
		bInput = cImage.PutDiskFolder(szOnCard, szOnPC);
	}
	for (i = 0; bInput && psSuite->aszFiles[i]; i++)
	{
		snprintf(szOnCard, sizeof(szOnCard), "%s\\%s", psSuite->szFolder, psSuite->aszFiles[i]);
		snprintf(szOnPC, sizeof(szOnPC), "%s" _FS_ "%s", psSuite->szSource, psSuite->aszFiles[i]);
		bInput = cImage.PutDiskFile(szOnCard, szOnPC);
	}
	bInput = bInput && cImage.Save(psSuite->szCardImage);
	cImage.Close();
	cImage.Kill();
	return bInput;
}


//////////////////////////////////////////////////////////////////////////
//
// A part of psSuite's program on the kernal: every psSuite->iParts'th of
// its calls from the iPart'th (the program's -part, TestLib's
// TestFiles.h), so RunParallel.py can run the parts side by side.  It is
// built with __HCP65_THREADS__ (its project says so), so its thread tests
// run on the kernal's threads, and without exceptions, as hcp65build
// builds it; what it reads goes on the card beside it.  It exits with the
// number of checks that failed, whose lines are printed here, and no stack
// overflowed.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalSuitePart(STestKernal* psKernal, const STestKernalSuite* psSuite, int iPart)
{
	STestKernalStatus	sStatus;
	SDebugProcess		sBreak;
	FILE*				pfFile;
	uint32				uiBreakAddress;
	SHCP65StackOverflow	sOverflow;
	bool				bInput;
	char				szLine[1024];
	char				szStartUp[128];

	if (!TestKernalCopyBlankCard(psSuite->szCardImage) ||
		!TestKernalPutExe(psSuite->szCardImage, psSuite->szPath, psSuite->szProject, psSuite->aszLibraries, HCP65_EXE_DEFAULT_HEAP, true, false) ||
		!TestKernalPutDriver(psSuite->szCardImage, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER) ||
		!TestKernalPutDriver(psSuite->szCardImage, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!FatPutDiskFileOnImage(psSuite->szCardImage, TEST_HCP65_FONT_PATH, TEST_HCP65_FONT) ||
		!TestKernalPutTables(psSuite->szCardImage))
	{
		AssertTrue(false);
		return;
	}
	bInput = TestKernalSuiteInputs(psSuite);
	AssertTrue(bInput);
	if (!bInput)
	{
		return;
	}
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (!pfFile)
	{
		return;
	}
	snprintf(szStartUp, sizeof(szStartUp), "%s -part %d/%d\r\nconsole uart\r\n", psSuite->szPath, iPart, psSuite->iParts);
	TestKernalBootPrint(psKernal, szStartUp, pfFile, &sStatus, &sBreak, &uiBreakAddress, true, psSuite->szCardImage, psSuite->szMachine, NULL, NULL, NULL, &sOverflow, TEST_HCP65_STANDARD_MAX_RUNS);
	if ((sStatus.uiExitCode != 0) || (sStatus.uiState != TEST_KERNAL_STATE_BOOT_EXITED))
	{
		//Where it broke, if the debug port was told (a break or a fault ends it before it prints), and the program's own
		//failures and the errors and warnings it logged (a logged error or a library's check breaks with no failure
		//printed), as it printed them (all it printed with bPrintAll), before the asserts: the first that fails ends the
		//test.
		printf("%s %d: exit %d, state %d, broke at $%06X in process $%02X\n", psSuite->szName, iPart, (int)sStatus.uiExitCode, (int)sStatus.uiState, (unsigned)uiBreakAddress, (unsigned)sBreak.uiProcess);
		rewind(pfFile);
		while (fgets(szLine, sizeof(szLine), pfFile))
		{
			if (psSuite->bPrintAll || (strncmp(szLine, "Failed", 6) == 0) || (strncmp(szLine, "Expected", 8) == 0) || (strncmp(szLine, "Actual", 6) == 0) || (strncmp(szLine, "Total", 5) == 0) ||
				(strncmp(szLine, "ERROR", 5) == 0) || (strncmp(szLine, "WARNING", 7) == 0))
			{
				printf("%s %d: %s", psSuite->szName, iPart, szLine);
			}
		}
		fflush(stdout);
	}
	fclose(pfFile);
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertInt(0, sOverflow.uiProcess);
}


//////////////////////////////////////////////////////////////////////////
//
// CommonLibraries' TestStandardLib as one program on the kernal
// (Tests/TestStandardLibHCP65's TESTSTD.EXE): StandardLib's object system
// locks and TestObjectsThreads runs on the kernal's threads.  All of it
// takes about 30 minutes, so it runs in TEST_HCP65_STANDARD_PARTS groups.
// The first of them took the longest, so it is halved: StandardLib0 and
// StandardLib4 each run every eighth call.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalStandardLibPart(STestKernal* psKernal, int iPart, int iParts = TEST_HCP65_STANDARD_PARTS)
{
	static const char*	aszLibraries[] = { "StandardLib", "TestLib", NULL };
	static const char*	aszFolders[] = { "Input", NULL };
	static const char*	aszFiles[] = { NULL };
	STestKernalSuite	sSuite;

	sSuite.szName = "TESTSTD";
	sSuite.szCardImage = TEST_HCP65_STANDARD_CARD_IMAGE;
	sSuite.szProject = TEST_HCP65_STANDARD_PROGRAM;
	sSuite.szPath = TEST_HCP65_STANDARD_PATH;
	sSuite.szFolder = TEST_HCP65_STANDARD_FOLDER;
	sSuite.aszLibraries = aszLibraries;
	sSuite.szMachine = TEST_HCP65_STANDARD_MACHINE;
	sSuite.szSource = TEST_HCP65_STANDARD_SOURCE;
	sSuite.aszFolders = aszFolders;
	sSuite.aszFiles = aszFiles;
	sSuite.iParts = iParts;
	sSuite.bPrintAll = getenv("TEST_HCP65_STANDARD_ALL") != NULL;
	TestKernalSuitePart(psKernal, &sSuite, iPart);
}


static void TestHCP65KernalStandardLib0(STestKernal* psKernal)	{ TestKernalStandardLibPart(psKernal, 0, TEST_HCP65_STANDARD_PARTS * 2); }
static void TestHCP65KernalStandardLib1(STestKernal* psKernal)	{ TestKernalStandardLibPart(psKernal, 1); }
static void TestHCP65KernalStandardLib2(STestKernal* psKernal)	{ TestKernalStandardLibPart(psKernal, 2); }
static void TestHCP65KernalStandardLib3(STestKernal* psKernal)	{ TestKernalStandardLibPart(psKernal, 3); }
static void TestHCP65KernalStandardLib4(STestKernal* psKernal)	{ TestKernalStandardLibPart(psKernal, TEST_HCP65_STANDARD_PARTS, TEST_HCP65_STANDARD_PARTS * 2); }


//////////////////////////////////////////////////////////////////////////
//
// CommonLibraries' TestBaseLib as one program on the kernal
// (Tests/TestBaseLibHCP65's TESTBASE.EXE), with its thread tests, which
// run on a W65C816 only here.  It runs in TEST_HCP65_BASE_PARTS groups.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalBaseLibPart(STestKernal* psKernal, int iPart)
{
	static const char*	aszLibraries[] = { "TestLib", NULL };
	static const char*	aszFolders[] = { "Input", "Finder", "InFile", NULL };
	static const char*	aszFiles[] = { "External.xml", "File.xml", "First.xml", "FirstExpected.xml", "Second.xml", "Third.xml", NULL };
	STestKernalSuite	sSuite;

	sSuite.szName = "TESTBASE";
	sSuite.szCardImage = TEST_HCP65_BASE_CARD_IMAGE;
	sSuite.szProject = TEST_HCP65_BASE_PROGRAM;
	sSuite.szPath = TEST_HCP65_BASE_PATH;
	sSuite.szFolder = TEST_HCP65_BASE_FOLDER;
	sSuite.aszLibraries = aszLibraries;
	sSuite.szMachine = TEST_HCP65_BASE_MACHINE;
	sSuite.szSource = TEST_HCP65_BASE_SOURCE;
	sSuite.aszFolders = aszFolders;
	sSuite.aszFiles = aszFiles;
	sSuite.iParts = TEST_HCP65_BASE_PARTS;
	sSuite.bPrintAll = false;
	TestKernalSuitePart(psKernal, &sSuite, iPart);
}


static void TestHCP65KernalBaseLib0(STestKernal* psKernal)	{ TestKernalBaseLibPart(psKernal, 0); }
static void TestHCP65KernalBaseLib1(STestKernal* psKernal)	{ TestKernalBaseLibPart(psKernal, 1); }


//////////////////////////////////////////////////////////////////////////
//
// Libc65's stdout and stderr under the kernal go to its console a line at
// a time.  On the Large machine the console is the Video Board's text;
// STARTUP.TXT's "console uart" sends it to the UART Board's TTL port as
// well, which the test reads back (as the emulator prints it).  Without the
// setting nothing goes to the UART.  And print.exe run by \OS\INIT.EXE,
// from STARTUP.TXT's "run" setting, after it has loaded the maths tables:
// INIT exits with its exit code.  And quick_exit's output under the kernal
// (argument 4).
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalPrint(STestKernal* psKernal)
{
	STestKernalStatus	sStatus;
	FILE*				pfFile;
	CChars				szText;
	CChars				szExpected;
	CChars				szLong;
	int					i;
	SDebugProcess		sBreak;
	uint32				uiBreakAddress;

	if (!TestKernalCopyBlankCard(TEST_HCP65_PRINT_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_PRINT_PATH, TEST_HCP65_PRINT_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!FatPutDiskFileOnImage(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_FONT_PATH, TEST_HCP65_FONT) ||
		!TestKernalPutExe(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_INIT_PATH, TEST_HCP65_INIT_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutTables(TEST_HCP65_PRINT_CARD_IMAGE))
	{
		AssertTrue(false);
		return;
	}
	szText.Init();
	szExpected.Init(TEST_HCP65_PRINT_TEXT);
	for (i = 0; i < 150; i++)
	{
		szExpected.Append((char)('a' + (i % 26)));
	}
	szExpected.Append("\n" TEST_HCP65_PRINT_LAST);

	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, TEST_HCP65_PRINT_PATH " 0\r\nconsole uart\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(0, sStatus.uiExitCode);
		AssertInt(DEBUG_PROCESS_ANY, sBreak.uiProcess);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString(szExpected.Text(), szText.Text());
		fclose(pfFile);
	}

	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, TEST_HCP65_PRINT_PATH " 0\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(0, sStatus.uiExitCode);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString("", szText.Text());
		fclose(pfFile);
	}

	//A failed check (argument 1: BaseLib's BREAK(), Libc65's __Break): what was waiting is printed, the program
	//ends with -1, the boot goes on, and the debug port was told the process and where in print.exe's code.
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, TEST_HCP65_PRINT_PATH " 1\r\nconsole uart\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(TEST_KERNAL_BREAK_EXIT_CODE, sStatus.uiExitCode);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString(TEST_HCP65_PRINT_BREAK_TEXT, szText.Text());
		AssertFalse(sBreak.uiProcess == DEBUG_PROCESS_ANY);
		AssertString(TEST_HCP65_PRINT_PATH, sBreak.szName);
		AssertTrue((uiBreakAddress >= 0x010000) && (uiBreakAddress < 0x200000));
		fclose(pfFile);
	}

	//A failed check as TestLib's fail one (argument 2): watched it still breaks and ends the program; unwatched it is
	//told no one and the program goes on, exiting with 2.
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, TEST_HCP65_PRINT_PATH " 2\r\nconsole uart\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(TEST_KERNAL_BREAK_EXIT_CODE, sStatus.uiExitCode);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString("Failing a check\n", szText.Text());
		AssertString(TEST_HCP65_PRINT_PATH, sBreak.szName);
		fclose(pfFile);
	}
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, TEST_HCP65_PRINT_PATH " 2\r\nconsole uart\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress, false);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(2, sStatus.uiExitCode);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString("Failing a check\nWent on\n", szText.Text());
		AssertInt(DEBUG_PROCESS_ANY, sBreak.uiProcess);
		fclose(pfFile);
	}

	//print.exe is linked with the maths tables: as STARTUP.TXT's program, with no INIT before it, its UserStart has had
	//the kernal load them (argument 3: its products are right; the memory they are in reads $CC until then).
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, TEST_HCP65_PRINT_PATH " 3\r\nconsole uart\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(3, sStatus.uiExitCode);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString("Products right\n", szText.Text());
		fclose(pfFile);
	}

	//quick_exit (argument 4): its exit code, the at_quick_exit functions the last registered first, the line the last
	//of them left not ended written as the program ends (UserStart.asm's UserExit), and not the atexit function or the
	//global's destructor.  [support.start.term] 12, 13
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, TEST_HCP65_PRINT_PATH " 4\r\nconsole uart\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(4, sStatus.uiExitCode);
		AssertInt(DEBUG_PROCESS_ANY, sBreak.uiProcess);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString("Before quick_exit\nRegistered second, run first\nRegistered first, run last", szText.Text());
		fclose(pfFile);
	}

	//INIT loads the tables and runs print.exe in place of the shell, then exits with print.exe's exit code: 0, then
	//-1 from the failed check (argument 1), which the debug port says print.exe failed.
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, TEST_HCP65_INIT_PATH "\r\nconsole uart\r\nrun " TEST_HCP65_PRINT_PATH "\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(0, sStatus.uiExitCode);
		AssertInt(DEBUG_PROCESS_ANY, sBreak.uiProcess);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString(szExpected.Text(), szText.Text());
		fclose(pfFile);
	}
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, TEST_HCP65_INIT_PATH "\r\nconsole uart\r\nrun " TEST_HCP65_PRINT_PATH " 1\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(TEST_KERNAL_BREAK_EXIT_CODE, sStatus.uiExitCode);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString(TEST_HCP65_PRINT_BREAK_TEXT, szText.Text());
		AssertString(TEST_HCP65_PRINT_PATH, sBreak.szName);
		fclose(pfFile);
	}

	//The command line: STARTUP.TXT's first line after the path, split by Libc65 into main's argv at
	//spaces and tabs, double quotes keeping spaces in a word; Init's run setting passes its line's rest the same way.
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, TEST_HCP65_PRINT_PATH "  15 one \"two  words\"\tthr\"e\"e  \r\nconsole uart\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(15, sStatus.uiExitCode);
		AssertInt(27, sStatus.uiBootArguments);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString("5 [" TEST_HCP65_PRINT_PATH "] [15] [one] [two  words] [three]\n", szText.Text());
		fclose(pfFile);
	}
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, TEST_HCP65_INIT_PATH "\r\nconsole uart\r\nrun " TEST_HCP65_PRINT_PATH " 15 \"\" last\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(15, sStatus.uiExitCode);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString("4 [" TEST_HCP65_PRINT_PATH "] [15] [] [last]\n", szText.Text());
		fclose(pfFile);
	}

	//Arguments KERNAL_COMMAND_LINE_SIZE long (128 bytes) are refused, not cut: the program isn't run.
	szLong.Init(TEST_HCP65_PRINT_PATH " 15 ");
	for (i = 3; i < 128; i++)
	{
		szLong.Append('x');
	}
	szLong.Append("\r\nconsole uart\r\n");
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootPrint(psKernal, szLong.Text(), pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_FAILED, sStatus.uiState);
		AssertInt(TEST_KERNAL_PROCESS_BAD_ARGUMENTS, sStatus.uiBootResult);
		AssertInt(128, sStatus.uiBootArguments);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString("", szText.Text());
		fclose(pfFile);
	}
	szLong.Kill();
	szExpected.Kill();
	szText.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// HCP65/Templates/Program, the program template New Project makes a
// program of: Hello.vcxproj built where it is, as \hello.exe, run as the
// start up program on the Print test's machine (its card made again here,
// so the group runs alone): it prints its line, which STARTUP.TXT's
// "console uart" sends to the UART too, and ends with 0.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalProgramTemplate(STestKernal* psKernal)
{
	STestKernalStatus	sStatus;
	FILE*				pfFile;
	CChars				szText;
	SDebugProcess		sBreak;
	uint32				uiBreakAddress;

	if (!TestKernalCopyBlankCard(TEST_HCP65_PRINT_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_PROGRAM_TEMPLATE_PATH, TEST_HCP65_PROGRAM_TEMPLATE, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!FatPutDiskFileOnImage(TEST_HCP65_PRINT_CARD_IMAGE, TEST_HCP65_FONT_PATH, TEST_HCP65_FONT))
	{
		AssertTrue(false);
		return;
	}
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		szText.Init();
		TestKernalBootPrint(psKernal, TEST_HCP65_PROGRAM_TEMPLATE_PATH "\r\nconsole uart\r\n", pfFile, &sStatus, &sBreak, &uiBreakAddress);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
		AssertInt(0, sStatus.uiExitCode);
		TestKernalReadPrinted(pfFile, &szText);
		AssertString(TEST_HCP65_PROGRAM_TEMPLATE_TEXT, szText.Text());
		szText.Kill();
		fclose(pfFile);
	}
}


//The HCP65's memory as a stack walk reads it, through its debugger's target: kernel mode's, or user mode's (the process
//the processor board names).
class CTestKernalStackMemory : public CAsm65StackMemory
{
public:
	CHCP65DebugTarget*	mpcTarget;

	bool	Read(EAsmStackSpace eSpace, uint32 uiAddress, void* pvDest, size uiBytes) override;
};


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CTestKernalStackMemory::Read(EAsmStackSpace eSpace, uint32 uiAddress, void* pvDest, size uiBytes)
{
	return mpcTarget->PeekSpaceMemory((eSpace == ASS_Kernel) ? 0 : 1, uiAddress, pvDest, uiBytes) == uiBytes;
}


//////////////////////////////////////////////////////////////////////////
//
// The name of the function of the walk's uiIndex'th frame, "" for code
// with no records.
//
//////////////////////////////////////////////////////////////////////////
static const char* TestKernalFrameName(CArrayAsmStackFrames* pasFrames, size uiIndex)
{
	SAsmStackFrame*		psFrame;

	psFrame = pasFrames->Get(uiIndex);
	return (psFrame && psFrame->psFunction) ? psFrame->psFunction->szName.Text() : "";
}


//////////////////////////////////////////////////////////////////////////
//
// Stopped at each of excepts.exe's kernal calls (KernalCopCall), its stack
// walked from the kernal's and the program's debug records goes through
// Start.asm's COP stub ("[Kernal call]") to the program's cop and on up
// the program's calls, reading the program's stack in user mode's memory
// from kernel mode; one of the calls is the heap's, from main.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalWalk(STestKernal* psKernal)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65DebugTarget		cTarget;
	CTestKernalStackMemory	cMemory;
	CAsmDebugInfo			cKernal;
	CAsmDebugInfo			cProgram;
	CAsmW65C816StackWalker	cWalker;
	CArrayAsmStackFrames	asFrames;
	SAsmStackRegisters		sRegisters;
	SAsmStackFrame*			psFrame;
	STestKernalStatus		sStatus;
	uint8*					puiRAM;
	uint32					uiStatus;
	uint32					uiAddress;
	uint8					uiCop;
	size					uiCalls;
	size					ui;
	bool					bMain;
	int						i;

	if (!TestKernalCopyBlankCard(TEST_HCP65_EXCEPTIONS_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_EXCEPTIONS_CARD_IMAGE, TEST_HCP65_EXCEPTIONS_PATH, TEST_HCP65_EXCEPTIONS_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false, true))
	{
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_EXCEPTIONS_CARD_IMAGE, TEST_HCP65_EXCEPTIONS_PATH, 0, &uiStatus);
	cKernal.Init();
	cProgram.Init();
	AssertTrue(cKernal.ReadFile(TEST_HCP65_KERNAL_DEBUG));
	AssertTrue(cProgram.ReadFile(TEST_HCP65_EXCEPTIONS_DEBUG));

	cHCP65.Init(TEST_HCP65_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_EXCEPTIONS_MACHINE))
	{
		cProgram.Kill();
		cKernal.Kill();
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	TestKernalStart(&cHCP65, psKernal);
	cTarget.Init(&cHCP65);
	cMemory.mpcTarget = &cTarget;
	cWalker.Init(&cMemory);
	cWalker.AddRecords(cKernal.GetRecords(), ASS_Kernel);
	cWalker.AddRecords(cProgram.GetRecords(), ASS_User);
	asFrames.Init();
	cHCP65.GetModeBreakpoints(true)->Add(psKernal->uiCopCall, true);

	puiRAM = cHCP65.GetMPURAM();
	uiCalls = 0;
	bMain = false;
	for (i = 0; i < TEST_HCP65_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_HCP65_RUN_CYCLES);
		if (cHCP65.IsAtBreakpoint())
		{
			//KernalCopCall, called by the stub, called by the program's cop, which a function of the program's called (a
			//UserCalls.asm entry, or the heap's): the walk ends at the start up's code (UserStart.asm), which has no records.
			uiCalls++;
			AsmW65C816StackRegisters(&sRegisters, cHCP65.GetMPU(), ASS_Kernel);
			cWalker.Walk(&sRegisters, &asFrames, 64);
			AssertTrue(asFrames.NumElements() >= 3);
			AssertString("KernalCopCall", TestKernalFrameName(&asFrames, 0));
			AssertString("[Kernal call]", TestKernalFrameName(&asFrames, 1));
			psFrame = asFrames.Get(2);
			AssertInt(ASS_User, psFrame->uiSpace);
			AssertTrue(cMemory.Read(ASS_User, psFrame->uiPC - 2, &uiCop, 1));
			AssertIntHex(0x02, uiCop);
			for (ui = 2; ui < asFrames.NumElements(); ui++)
			{
				AssertInt(ASS_User, asFrames.Get(ui)->uiSpace);
				bMain |= strcmp(TestKernalFrameName(&asFrames, ui), "main") == 0;
			}
			AssertString("", TestKernalFrameName(&asFrames, asFrames.NumElements() - 1));

			//The process's memory written from kernel mode, as a debugger edits a variable: below its stack, which kernel
			//mode's memory at the same address isn't.
			if (uiCalls == 1)
			{
				uiAddress = psFrame->GetS() - 16;
				uiCop = 0xA5;
				AssertSize(1, cTarget.PokeSpaceMemory(1, uiAddress, &uiCop, 1));
				AssertIntHex(0xA5, *cHCP65.MemoryAt(uiAddress, false));
				AssertTrue(cHCP65.MemoryAt(uiAddress, false) != cHCP65.MemoryAt(uiAddress, true));
			}
			continue;
		}
		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	AssertTrue(uiCalls >= 2);
	AssertTrue(bMain);
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_HCP65_EXCEPTIONS_EXIT, sStatus.uiExitCode);

	asFrames.Kill();
	cWalker.Kill();
	cTarget.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
	cProgram.Kill();
	cKernal.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Without a memory board the kernal scans the devices and stops: the SD
// Card Board has nothing to read into.  Its heap is MPU RAM's, so it gets
// that far.  A private board's memory isn't main memory, though it is
// given a window: the top one, 3.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalNoMainMemory(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CTestPrivateBoard*	pcPrivate;
	STestKernalStatus	sStatus;
	uint32				uiStatus;
	int					i;

	//Its machine's card is the boot test's, made here too: a part (TestFiles.h) runs this without the boot test.
	if (!TestKernalPutFiles())
	{
		return;
	}

	uiStatus = TEST_KERNAL_STATUS_ADDRESS;
	cHCP65.Init(TEST_HCP65_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_NO_MEMORY_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	pcPrivate = (CTestPrivateBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_PRIVATE_SOCKET, TEST_HCP65_PRIVATE_TYPE);
	AssertTrue(cHCP65.LoadROM(psKernal->cBoot.GetImage(), HCP65_ROM_SIZE));
	cHCP65.Reset();
	sStatus.uiState = 0;
	for (i = 0; (i < TEST_HCP65_MAX_RUNS) && !TestKernalIsDone(&sStatus) && !cHCP65.IsStopped(); i++)
	{
		cHCP65.Run(TEST_HCP65_RUN_CYCLES);
		TestKernalReadStatus(cHCP65.GetMPURAM(), uiStatus, &sStatus);
	}
	AssertInt(TEST_KERNAL_STATE_NO_MAIN_MEMORY, sStatus.uiState);
	AssertInt(0, sStatus.uiMainBanks);
	AssertInt((1 << TEST_HCP65_SD_SOCKET) | (1 << TEST_HCP65_PRIVATE_SOCKET), sStatus.uiDevices);
	AssertInt(3, cHCP65.GetMemoryChannel()->GetSocketWindow(TEST_HCP65_SOCKET_X));
	AssertInt(2 * HCP65_MEMORY_CHIP_SIZE, pcPrivate->FirstChanged(0));
	AssertInt(0, pcSDCard->NumSectorsRead());
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The character whose glyph is the cell at (uiColumn, uiRow) of the
// picture, either way round (the cursor's cell may be inverted); '?' if
// none is.
//
//////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////
//
// The console's font (an SFT container of 256 transparent images of 8 by
// 16: SupportLib/SFTCommon.h) as each glyph's 16 rows, a row a byte with its
// leftmost pixel bit 7.
//
//////////////////////////////////////////////////////////////////////////
bool TestConsoleReadFont(uint8* puiFont)
{
	static uint8	auiFile[0x10000];
	FILE*			pFile;
	size			uiSize;
	size			uiPosition;
	size			uiCode;
	size			uiNext;
	size			uiGlyph;
	size			x;
	size			y;
	size			i;
	uint8			c;

	pFile = fopen(TEST_HCP65_FONT, "rb");
	if (!pFile)
	{
		return false;
	}
	uiSize = fread(auiFile, 1, sizeof(auiFile), pFile);
	fclose(pFile);
	memset(auiFile + uiSize, 0, sizeof(auiFile) - uiSize);
	memset(puiFont, 0, TEST_HCP65_FONT_SIZE);
	if ((uiSize < SFT_CONTAINER_SIZE) || (auiFile[0] != (SFT_MAGIC & 0xFF)) || (auiFile[1] != (SFT_MAGIC >> 8)) || (auiFile[2] != SFT_VERSION) ||
		(auiFile[3] != SFT_TYPE_CONTAINER) || (auiFile[4] != 0) || (auiFile[5] != 1))
	{
		return false;
	}

	uiPosition = SFT_CONTAINER_SIZE;
	for (uiGlyph = 0; uiGlyph < 256; uiGlyph++)
	{
		uiNext = auiFile[uiPosition] | ((size)auiFile[uiPosition + 1] << 8);
		x = 0;
		y = 0;
		if ((auiFile[uiPosition + 2 + 2] != SFT_VERSION) || (auiFile[uiPosition + 2 + 3] != SFT_TYPE_TRANSPARENT))
		{
			return false;
		}
		for (uiCode = uiPosition + 2 + SFT_IMAGE_SIZE; (uiCode < uiSize) && (auiFile[uiCode] != 0); )
		{
			c = auiFile[uiCode++];
			if (c >= 0xE0)
			{
				//A mixed run: its pixels that aren't 0.
				c = (uint8)((c & 0x1F) + 1);
				if ((y >= 16) || (x + c > 8))
				{
					return false;
				}
				for (i = 0; i < c; i++, x++)
				{
					if (auiFile[uiCode + i] != 0)
					{
						puiFont[uiGlyph * 16 + y] |= (uint8)(0x80 >> x);
					}
				}
				uiCode += c;
			}
			else if (c >= 0xC0)
			{
				y += (c & 0x1F) + 1;
				x = 0;
			}
			else if (c >= 0x80)
			{
				x += (c & 0x3F) + 1;
			}
			else
			{
				if ((y >= 16) || (x + c > 8))
				{
					return false;
				}
				for (i = 0; i < c; i++, x++)
				{
					puiFont[uiGlyph * 16 + y] |= (uint8)(0x80 >> x);
				}
				uiCode += c;
			}
		}
		if ((uiGlyph < 255) && ((uiNext == 0) || (uiPosition + uiNext + 2 + SFT_IMAGE_SIZE > uiSize)))
		{
			return false;
		}
		uiPosition += uiNext;
	}
	return true;
}


static char TestConsoleCell(STestConsole* psConsole, uint32 uiWidth, uint32 uiColumn, uint32 uiRow)
{
	uint8	auiCell[16];
	uint8	uiByte;
	uint32	uiPixel;
	uint32	x;
	uint32	y;
	int		c;
	int		iInverted;

	for (y = 0; y < 16; y++)
	{
		uiByte = 0;
		for (x = 0; x < 8; x++)
		{
			uiPixel = psConsole->puiFrame[(uiRow * 16 + y) * uiWidth + uiColumn * 8 + x];
			if (uiPixel != TEST_HCP65_CONSOLE_PAPER)
			{
				uiByte |= (uint8)(0x80 >> x);
			}
		}
		auiCell[y] = uiByte;
	}
	for (iInverted = 0; iInverted < 2; iInverted++)
	{
		for (c = ' '; c < 0x100; c++)
		{
			for (y = 0; y < 16; y++)
			{
				if (auiCell[y] != (uint8)(iInverted ? ~psConsole->auiFont[c * 16 + y] : psConsole->auiFont[c * 16 + y]))
				{
					break;
				}
			}
			if (y == 16)
			{
				return (char)c;
			}
		}
	}
	return '?';
}


//////////////////////////////////////////////////////////////////////////
//
// What the Video Board shows, read back a cell at a time, each row a line
// without its trailing spaces.  False if it isn't in one of text's three
// modes.
//
//////////////////////////////////////////////////////////////////////////
bool TestConsoleScreen(STestConsole* psConsole, CChars* pszScreen)
{
	uint32	uiWidth;
	uint32	uiHeight;
	uint32	uiRow;
	uint32	uiColumn;
	uint32	uiColumns;
	char	szLine[TEST_HCP65_SCREEN_COLUMNS + 1];
	int		iEnd;

	pszScreen->Kill();
	pszScreen->Init();
	uiColumns = psConsole->pcVideo->GetActiveWidth() / 8;
	if ((uiColumns < 80) || (uiColumns > TEST_HCP65_SCREEN_COLUMNS) ||
		!psConsole->pcVideo->GetFrame(psConsole->puiFrame, uiColumns * 8, 768, &uiWidth, &uiHeight) || (uiWidth != uiColumns * 8))
	{
		return false;
	}
	for (uiRow = 0; uiRow < uiHeight / 16; uiRow++)
	{
		for (uiColumn = 0; uiColumn < uiColumns; uiColumn++)
		{
			szLine[uiColumn] = TestConsoleCell(psConsole, uiWidth, uiColumn, uiRow);
		}
		for (iEnd = (int)uiColumns; (iEnd > 0) && (szLine[iEnd - 1] == ' '); iEnd--)
		{
		}
		szLine[iEnd] = '\0';
		pszScreen->Append(szLine);
		pszScreen->Append('\n');
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs the machine until szText is on the screen, which is then in
// *pszScreen.  False if it isn't in TEST_HCP65_SHELL_MAX_RUNS.
//
//////////////////////////////////////////////////////////////////////////
bool TestConsoleRunUntil(STestConsole* psConsole, const char* szText, CChars* pszScreen)
{
	STestKernalStatus	sStatus;
	int					i;

	for (i = 0; i < TEST_HCP65_SHELL_MAX_RUNS; i++)
	{
		psConsole->cHCP65.Run(TEST_UART_RUN_CYCLES);
		if (((i % 10) == 9) && TestConsoleScreen(psConsole, pszScreen) && strstr(pszScreen->Text(), szText))
		{
			return true;
		}
		TestKernalReadStatus(psConsole->cHCP65.GetMPURAM(), psConsole->uiStatus, &sStatus);
		if (TestKernalIsDone(&sStatus) || psConsole->cHCP65.IsStopped())
		{
			break;
		}
	}
	if (getenv("TEST_HCP65_VERBOSE"))
	{
		printf("Not on the screen: [%s], PC $%06X, screen:\n%s\n", szText, psConsole->cHCP65.GetMPU()->GetProgramAddress(), pszScreen->Text());
		fflush(stdout);
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// szText typed on the keyboard, a key at a time: lower case letters,
// digits, spaces, '\\', '.' and '\r' (Enter).
//
//////////////////////////////////////////////////////////////////////////
void TestConsoleType(STestConsole* psConsole, const char* szText)
{
	char	szKey[2];
	char	c;

	for (; *szText; szText++)
	{
		c = *szText;
		szKey[1] = '\0';
		if ((c >= 'a') && (c <= 'z'))
		{
			szKey[0] = (char)(c - 'a' + 'A');
			psConsole->cKeyboard.Key(szKey, true);
			psConsole->cKeyboard.Key(szKey, false);
		}
		else if (c == ' ')
		{
			psConsole->cKeyboard.Key("Space", true);
			psConsole->cKeyboard.Key("Space", false);
		}
		else if (c == '\r')
		{
			psConsole->cKeyboard.Key("Enter", true);
			psConsole->cKeyboard.Key("Enter", false);
		}
		else if (c == '\x1B')
		{
			psConsole->cKeyboard.Key("Escape", true);
			psConsole->cKeyboard.Key("Escape", false);
		}
		else
		{
			szKey[0] = c;
			psConsole->cKeyboard.Key(szKey, true);
			psConsole->cKeyboard.Key(szKey, false);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The colour a pixel of uiValue is in SFTColours' palette.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestSpritesColour(uint8 uiValue)
{
	uint32	uiRed;
	uint32	uiGreen;
	uint32	uiBlue;

	uiRed = uiValue & 7;
	uiGreen = (uiValue >> 3) & 7;
	uiBlue = (uiValue >> 6) & 3;
	uiRed = (uiRed << 5) | (uiRed << 2) | (uiRed >> 1);
	uiGreen = (uiGreen << 5) | (uiGreen << 2) | (uiGreen >> 1);
	uiBlue = (uiBlue << 6) | (uiBlue << 4) | (uiBlue << 2) | uiBlue;
	return 0xFF000000 | (uiRed << 16) | (uiGreen << 8) | uiBlue;
}


//////////////////////////////////////////////////////////////////////////
//
// Output/STAGE.SFT (TestKernalMakeSprites), to free; NULL if it can't be
// read.
//
//////////////////////////////////////////////////////////////////////////
uint8* TestSpritesReadStage(void)
{
	FILE*	pFile;
	uint8*	puiStage;
	size_t	uiRead;

	pFile = fopen(TEST_HCP65_STAGE_FILE, "rb");
	if (!pFile)
	{
		return NULL;
	}
	puiStage = (uint8*)malloc(sizeof(SSFTImage) + 640 * 400);
	uiRead = fread(puiStage, 1, sizeof(SSFTImage) + 640 * 400, pFile);
	fclose(pFile);
	if (uiRead != sizeof(SSFTImage) + 640 * 400)
	{
		free(puiStage);
		return NULL;
	}
	return puiStage;
}


//////////////////////////////////////////////////////////////////////////
//
// The colour the stage is at (x, y) on the screen.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestSpritesStage(const uint8* puiStage, uint32 x, uint32 y)
{
	return TestSpritesColour(puiStage[sizeof(SSFTImage) + (y - TEST_SPRITES_STAGE_Y) * 640 + x]);
}


//////////////////////////////////////////////////////////////////////////
//
// Where Maki is in the frame: the first and last pixels of the row through
// her that aren't the stage's.  False if there are none, or they are
// further apart than she is wide.
//
//////////////////////////////////////////////////////////////////////////
static bool TestSpritesFindMaki(const uint32* puiFrame, const uint8* puiStage, int* piLeft, int* piRight)
{
	int		x;

	*piLeft = -1;
	*piRight = -1;
	for (x = 0; x < 640; x++)
	{
		if (puiFrame[TEST_SPRITES_MAKI_ROW * 640 + x] != TestSpritesStage(puiStage, (uint32)x, TEST_SPRITES_MAKI_ROW))
		{
			if (*piLeft < 0)
			{
				*piLeft = x;
			}
			*piRight = x;
		}
	}
	return (*piLeft >= 0) && ((*piRight - *piLeft) < TEST_SPRITES_MAKI_WIDTH);
}


//////////////////////////////////////////////////////////////////////////
//
// The screen's last frame, and where Maki is in it (TestSpritesFindMaki).
//
//////////////////////////////////////////////////////////////////////////
bool TestSpritesFrame(STestConsole* psConsole, const uint8* puiStage, int* piLeft, int* piRight)
{
	uint32	uiWidth;
	uint32	uiHeight;

	if (!psConsole->pcVideo->GetFrame(psConsole->puiFrame, 640, 480, &uiWidth, &uiHeight) || (uiWidth != 640) || (uiHeight != 480))
	{
		return false;
	}
	return TestSpritesFindMaki(psConsole->puiFrame, puiStage, piLeft, piRight);
}


//////////////////////////////////////////////////////////////////////////
//
// How many of the flower's pixels (Output/FLOWER.SFT, a transparent SFT
// image, at its place on the screen) the frame shows as the stage, and in
// *piPixels how many it has; -1 if it can't be read.  All of them is the
// flower in front of whatever was drawn there.
//
//////////////////////////////////////////////////////////////////////////
int TestSpritesFlowerShown(const uint32* puiFrame, const uint8* puiStage, int* piPixels)
{
	FILE*	pFile;
	uint8	auiFlower[0x4000];
	size_t	uiSize;
	size_t	uiAt;
	uint8	uiCode;
	int		iCount;
	int		x;
	int		y;
	int		i;
	int		iShown;

	pFile = fopen(TEST_HCP65_FLOWER_FILE, "rb");
	if (!pFile)
	{
		return -1;
	}
	uiSize = fread(auiFlower, 1, sizeof(auiFlower), pFile);
	fclose(pFile);
	*piPixels = 0;
	iShown = 0;
	x = 0;
	y = 0;
	for (uiAt = sizeof(SSFTImage); uiAt < uiSize; )
	{
		uiCode = auiFlower[uiAt++];
		if (uiCode == SFT_RUN_END)
		{
			return iShown;
		}
		if ((uiCode >= SFT_RUN_ROWS) && (uiCode < SFT_RUN_MIXED))
		{
			y += (uiCode & SFT_RUN_ROWS_MASK) + 1;
			x = 0;
			continue;
		}
		if ((uiCode >= SFT_RUN_SKIP) && (uiCode < SFT_RUN_ROWS))
		{
			x += (uiCode & SFT_RUN_COUNT_MASK) + 1;
			continue;
		}
		iCount = (uiCode >= SFT_RUN_MIXED) ? (uiCode & SFT_RUN_MIXED_MASK) + 1 : uiCode;
		for (i = 0; i < iCount; i++)
		{
			if ((uiCode < SFT_RUN_MIXED) || (auiFlower[uiAt + i] != SFT_PIXEL_TRANSPARENT))
			{
				(*piPixels)++;
				if (puiFrame[(TEST_SPRITES_FLOWER_Y + y) * 640 + TEST_SPRITES_FLOWER_X + x + i] == TestSpritesStage(puiStage, (uint32)(TEST_SPRITES_FLOWER_X + x + i), (uint32)(TEST_SPRITES_FLOWER_Y + y)))
				{
					iShown++;
				}
			}
		}
		uiAt += iCount;
		x += iCount;
	}
	return -1;
}


//////////////////////////////////////////////////////////////////////////
//
// sprites typed at the prompt, and its picture checked: black, with the
// stage from y 40 (Sprites.cpp) and Maki standing on it in the middle.
// It is left running, waiting for Escape: a key that isn't doesn't end
// it.
//
//////////////////////////////////////////////////////////////////////////
void TestConsoleSprites(STestConsole* psConsole, const uint8* puiStage, bool bGraphics)
{
	int		iLeft;
	int		iRight;
	bool	bShown;
	int		i;
	int		x;
	int		y;
	int		iSmall;

	TestConsoleType(psConsole, "sprites\r");
	bShown = false;
	iLeft = 0;
	iRight = 0;
	for (i = 0; (i < 4000) && !bShown; i++)
	{
		psConsole->cHCP65.Run(TEST_UART_RUN_CYCLES);
		if ((i % 10) == 9)
		{
			bShown = TestSpritesFrame(psConsole, puiStage, &iLeft, &iRight) && (psConsole->puiFrame[50 * 640 + 10] == TestSpritesStage(puiStage, 10, 50));
		}
	}
	AssertLong(0, (int64)psConsole->pcPS2->GetPort(0)->NumLost());
	AssertTrue(bShown);
	AssertInt((int)0xFF000000, (int)psConsole->puiFrame[20 * 640 + 600]);
	AssertInt((int)0xFF000000, (int)psConsole->puiFrame[470 * 640 + 630]);
	AssertInt((int)TestSpritesStage(puiStage, 0, 40), (int)psConsole->puiFrame[40 * 640 + 0]);
	AssertInt((int)TestSpritesStage(puiStage, 320, 100), (int)psConsole->puiFrame[100 * 640 + 320]);
	AssertInt((int)TestSpritesStage(puiStage, 639, 439), (int)psConsole->puiFrame[439 * 640 + 639]);
	AssertTrue(iLeft >= TEST_SPRITES_MAKI_START_X);
	AssertTrue(iRight < TEST_SPRITES_MAKI_START_X + TEST_SPRITES_MAKI_WIDTH);
	AssertTrue(iRight - iLeft > 10);

	//Maki small above the stage, facing right and (mirrored) left: scaled blits, which only a Graphics Board draws.
	iSmall = 0;
	for (y = TEST_SPRITES_SMALL_Y; y < TEST_SPRITES_SMALL_Y + TEST_SPRITES_SMALL_HEIGHT; y++)
	{
		for (x = TEST_SPRITES_SMALL_X; x < TEST_SPRITES_SMALL_X + 2 * TEST_SPRITES_SMALL_WIDTH + 4; x++)
		{
			if (psConsole->puiFrame[y * 640 + x] != 0xFF000000)
			{
				iSmall++;
			}
		}
	}
	if (bGraphics)
	{
		AssertTrue(iSmall > 100);
	}
	else
	{
		AssertInt(0, iSmall);
	}

	TestConsoleType(psConsole, " ");
	for (i = 0; i < 20; i++)
	{
		psConsole->cHCP65.Run(TEST_UART_RUN_CYCLES);
	}
	AssertTrue(TestSpritesFrame(psConsole, puiStage, &iLeft, &iRight));
}


//////////////////////////////////////////////////////////////////////////
//
// Types szMode, the shell's mode command, and runs the machine until the
// Video Board's lines are uiWidth pixels at uiClockRate.
//
//////////////////////////////////////////////////////////////////////////
static bool TestConsoleMode(STestConsole* psConsole, const char* szMode, uint32 uiWidth, uint64 uiClockRate)
{
	int		i;

	TestConsoleType(psConsole, szMode);
	for (i = 0; i < 2000; i++)
	{
		psConsole->cHCP65.Run(TEST_UART_RUN_CYCLES);
		if ((psConsole->pcVideo->GetActiveWidth() == uiWidth) && (psConsole->pcVideo->GetPixelClockRate() == uiClockRate))
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs the shell's help iTimes, enough to scroll: the last one's end is at
// the bottom of the screen, and the driver has not touched the row table
// or the palettes while a line was shown, nor kept interrupts out for long
// enough to lose a key.
//
//////////////////////////////////////////////////////////////////////////
static void TestConsoleScroll(STestConsole* psConsole, int iTimes, CChars* pszScreen)
{
	uint32	uiAccesses;
	int		i;

	uiAccesses = psConsole->pcVideo->GetShownRAMAccesses();
	for (i = 0; i < iTimes; i++)
	{
		TestConsoleType(psConsole, "help\r");
		psConsole->cHCP65.Run(TEST_UART_RUN_CYCLES * 20);
		AssertTrue(TestConsoleRunUntil(psConsole, TEST_HCP65_SHELL_HELP_END, pszScreen));
	}
	AssertTrue(pszScreen->EndsWith(TEST_HCP65_SHELL_HELP_END));
	AssertInt((int)uiAccesses, (int)psConsole->pcVideo->GetShownRAMAccesses());
	AssertLong(0, (int64)psConsole->pcPS2->GetPort(0)->NumLost());
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the lines below 800x600's last whole row of text are blank.
//
//////////////////////////////////////////////////////////////////////////
static bool TestConsoleBelowRows(STestConsole* psConsole)
{
	uint32	uiWidth;
	uint32	uiHeight;
	uint32	i;

	if (!psConsole->pcVideo->GetFrame(psConsole->puiFrame, 800, 600, &uiWidth, &uiHeight) || (uiWidth != 800) || (uiHeight != 600))
	{
		return false;
	}
	for (i = (uiHeight / 16) * 16 * uiWidth; i < uiHeight * uiWidth; i++)
	{
		if (psConsole->puiFrame[i] != TEST_HCP65_CONSOLE_PAPER)
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Boots the system card (Output/SDCard.img) at the real board's 20MHz with
// the SD Card Board, the Video Board, the PS2 Board (the test's keyboard
// in port 1) and a Memory Board: the console is the Video Board's text,
// 640x480's 80 by 30 in CONSOLE.SFT, and the keyboard.  The shell's
// banner and prompt are on the screen; what is typed is echoed and done;
// a listing longer than the screen scrolls it; Caps Lock types capitals
// and lights its LED; mode 2 is 1024x768's 128 by 48 and mode 1
// 800x600's 100 by 37, and each scrolls in the vertical blanks.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalConsole(STestKernal* psKernal)
{
	STestConsole		sConsole;
	STestKernalStatus	sStatus;
	CHCP65SDCard*		pcSDCard;
	CChars				szScreen;
	uint8*				puiStage;
	uint32				uiWidth;
	uint32				uiHeight;

	AssertTrue(TestConsoleReadFont(sConsole.auiFont));
	if (!TestKernalPutSystemFiles())
	{
		return;
	}
	sConsole.uiStatus = TEST_KERNAL_STATUS_ADDRESS;
	sConsole.puiFrame = (uint32*)malloc(1024 * 768 * sizeof(uint32));

	sConsole.cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&sConsole.cMainboard, &sConsole.cHCP65, TEST_HCP65_CONSOLE_MACHINE))
	{
		free(sConsole.puiFrame);
		sConsole.cHCP65.Kill();
		sConsole.cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&sConsole.cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&sConsole.cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	sConsole.pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&sConsole.cMainboard, TEST_HCP65_VIDEO_SOCKET, HCP65_VIDEO_BOARD_NAME);
	sConsole.pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&sConsole.cMainboard, TEST_HCP65_PS2_SOCKET, HCP65_PS2_BOARD_NAME);
	sConsole.cKeyboard.Init();
	sConsole.cKeyboard.Attach(sConsole.pcPS2->GetPort(0));
	sConsole.pcPS2->GetPort(1)->SetPlugged(false);
	TestKernalStart(&sConsole.cHCP65, psKernal);

	//The shell's banner and its prompt, in light grey on black.
	szScreen.Init();
	AssertTrue(TestConsoleRunUntil(&sConsole, TEST_HCP65_SHELL_BANNER "\n/ $\n", &szScreen));
	AssertTrue(szScreen.StartsWith(TEST_HCP65_SHELL_BANNER "\n/ $\n"));
	TestKernalReadStatus(sConsole.cHCP65.GetMPURAM(), sConsole.uiStatus, &sStatus);
	AssertInt((1 << TEST_HCP65_VIDEO_SOCKET) | (1 << TEST_HCP65_PS2_SOCKET), sStatus.uiLoadedDrivers);
	AssertLong(25175000, (int64)sConsole.pcVideo->GetPixelClockRate());
	AssertTrue(sConsole.pcVideo->GetFrame(sConsole.puiFrame, 640, 480, &uiWidth, &uiHeight));
	AssertInt(TEST_HCP65_CONSOLE_INK, sConsole.puiFrame[4 * 640 + 1]);  //The banner's H: its left stroke, and inside it.
	AssertInt(TEST_HCP65_CONSOLE_PAPER, sConsole.puiFrame[4 * 640 + 3]);

	//What is typed is shown, then done.
	TestConsoleType(&sConsole, "cat hello.txt\r");
	AssertTrue(TestConsoleRunUntil(&sConsole, "/ $ cat hello.txt\nHello from the SD card.\n/ $\n", &szScreen));
	TestConsoleType(&sConsole, "mode\r");
	AssertTrue(TestConsoleRunUntil(&sConsole, "/ $ mode\n80 columns, 30 rows\n/ $\n", &szScreen));

	//Caps Lock types capitals, and its LED is lit.
	sConsole.cKeyboard.Key("Caps Lock", true);
	sConsole.cKeyboard.Key("Caps Lock", false);
	TestConsoleType(&sConsole, "pwd");
	AssertTrue(TestConsoleRunUntil(&sConsole, "/ $ PWD\n", &szScreen));
	sConsole.cKeyboard.Key("Caps Lock", true);
	sConsole.cKeyboard.Key("Caps Lock", false);
	TestConsoleType(&sConsole, "\r");
	AssertTrue(TestConsoleRunUntil(&sConsole, "PWD isn't a command or a program.\n/ $\n", &szScreen));
	AssertInt(0, sConsole.cKeyboard.GetLEDs());

	//help is longer than what is left of the screen: it scrolls, the last line at the bottom.
	TestConsoleScroll(&sConsole, 2, &szScreen);
	AssertFalse(strstr(szScreen.Text(), TEST_HCP65_SHELL_BANNER) != NULL);

	puiStage = TestSpritesReadStage();
	AssertTrue(puiStage != NULL);
	TestConsoleSprites(&sConsole, puiStage, false);
	free(puiStage);
	TestConsoleType(&sConsole, "\x1B");
	AssertTrue(TestConsoleRunUntil(&sConsole, "/ $\n", &szScreen));
	AssertFalse(strstr(szScreen.Text(), "sprites") != NULL);
	AssertFalse(strstr(szScreen.Text(), "?") != NULL);

	//mode 2: 1024x768, 128 by 48, cleared.
	AssertTrue(TestConsoleMode(&sConsole, "mode 2\r", 1024, 65000000));
	TestConsoleScroll(&sConsole, 4, &szScreen);

	//mode 1: 800x600, whose last 8 lines are below the last row.
	AssertTrue(TestConsoleMode(&sConsole, "mode 1\r", 800, 40000000));
	TestConsoleScroll(&sConsole, 3, &szScreen);
	AssertTrue(TestConsoleBelowRows(&sConsole));

	AssertFalse(sConsole.cHCP65.IsStopped());
	szScreen.Kill();
	sConsole.cKeyboard.Kill();
	free(sConsole.puiFrame);
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	sConsole.cHCP65.Kill();
	sConsole.cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// With TEST_HCP65_TIMES set, the kernal test that was running
// (TestKernalRuns), if any: how long it took, and how much of that was
// building programs, drivers and the kernal (TestKernalBuilt).
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalEndTime(void)
{
	if (gszTestKernalTimed && getenv("TEST_HCP65_TIMES"))
	{
		printf("kernal test %s: %.1fs, building %.1fs\n", gszTestKernalTimed, (double)(GetDebugMicroseconds() - giTestKernalTimedStart) / 1000000.0,
			   (double)(giTestKernalBuildMicroseconds - giTestKernalTimedBuild) / 1000000.0);
		fflush(stdout);
	}
	gszTestKernalTimed = NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the kernal test szName (TestHCP65Kernal<szName>) runs: all of
// them do unless TEST_HCP65_KERNAL_ONLY names one.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalRuns(const char* szName)
{
	const char*	szOnly;
	bool		bRuns;

	TestKernalEndTime();
	szOnly = getenv("TEST_HCP65_KERNAL_ONLY");
	bRuns = !szOnly || (strcmp(szOnly, szName) == 0);
	if (bRuns)
	{
		gszTestKernalTimed = szName;
		giTestKernalTimedStart = GetDebugMicroseconds();
		giTestKernalTimedBuild = giTestKernalBuildMicroseconds;
	}
	return bRuns;
}


//////////////////////////////////////////////////////////////////////////
//
// The coprocessor tests, one group.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65KernalCoprocessors(STestKernal* psKernal)
{
	TestHCP65KernalCoprocessor(psKernal);
	TestHCP65KernalCoprocessorMatrix(psKernal);
	TestHCP65KernalCoprocessorTemplate(psKernal);
	TestHCP65KernalCoprocessorKernal(psKernal);
}


//The kernal tests' groups, in the order they run: each is a call (TEST_PART) a part can run (TestFiles.h), and
//TEST_HCP65_KERNAL_ONLY=<name> runs only one.
struct STestKernalGroup
{
	const char*	szName;
	void		(*fTest)(STestKernal* psKernal);
};
static const STestKernalGroup gasTestKernalGroups[] =
{
	{ "Boot", TestHCP65KernalBoot },
	{ "UART", TestHCP65KernalUART },
	{ "VIA", TestHCP65KernalVIA },
	{ "Coprocessor", TestHCP65KernalCoprocessors },
	{ "CoprocDebug", TestHCP65KernalCoprocessorDebug },
	{ "CoprocShare", TestHCP65KernalCoprocessorShare },
	{ "PS2", TestHCP65KernalPS2 },
	{ "Mouse", TestHCP65KernalMouse },
	{ "Pointer", TestHCP65KernalPointer },
	{ "PointerDrawn", TestHCP65KernalPointerDrawn },
	{ "PointerFull", TestHCP65KernalPointerFull },
	{ "PointerFollow", TestHCP65KernalPointerFollow },
	{ "Window", TestHCP65KernalWindow },
	{ "DRGView", TestHCP65KernalDRGView },
	{ "Shell", TestHCP65KernalShell },
	{ "Clock", TestHCP65KernalClock },
	{ "Cards", TestHCP65KernalCards },
	{ "Console", TestHCP65KernalConsole },
	{ "Blitter", TestHCP65KernalBlitter },
	{ "Copies", TestHCP65KernalCopies },
	{ "SharedCopies", TestHCP65KernalSharedCopies },
	{ "LCD", TestHCP65KernalLCD },
	{ "Video", TestHCP65KernalVideo },
	{ "NoMainMemory", TestHCP65KernalNoMainMemory },
	{ "Exceptions", TestHCP65KernalExceptions },
	{ "Walk", TestHCP65KernalWalk },
	{ "Large", TestHCP65KernalLarge },
	{ "Print", TestHCP65KernalPrint },
	{ "Program", TestHCP65KernalProgramTemplate },
	{ "Multitask", TestHCP65KernalMultitask },
	{ "Threads", TestHCP65KernalThreads },
	{ "StandardLib0", TestHCP65KernalStandardLib0 },
	{ "StandardLib1", TestHCP65KernalStandardLib1 },
	{ "StandardLib2", TestHCP65KernalStandardLib2 },
	{ "StandardLib3", TestHCP65KernalStandardLib3 },
	{ "StandardLib4", TestHCP65KernalStandardLib4 },
	{ "BaseLib0", TestHCP65KernalBaseLib0 },
	{ "BaseLib1", TestHCP65KernalBaseLib1 },
	{ "Full", TestHCP65KernalFull },
	{ "FullDebug", TestHCP65KernalFullDebug },
	{ "Files", TestHCP65KernalFiles },
	{ "Codabase", TestHCP65KernalCodabase },
	{ "LowBanks", TestHCP65KernalLowBanks },
	{ "LowBoards", TestHCP65KernalLowBoards },
	{ "LowDebug", TestHCP65KernalLowDebug },
	{ "LowWatch", TestHCP65KernalLowWatch },
	{ "LowCost", TestHCP65KernalLowCost },
	{ "Profile", TestHCP65KernalProfile },
	{ "Damaged", TestHCP65KernalDamaged },
	{ "DamagedDrivers", TestHCP65KernalDamagedDrivers },
};
#define TEST_KERNAL_GROUPS	(sizeof(gasTestKernalGroups) / sizeof(gasTestKernalGroups[0]))


//////////////////////////////////////////////////////////////////////////
//
// psGroup's tests, unless TEST_HCP65_KERNAL_ONLY names another group.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalGroup(STestKernal* psKernal, const STestKernalGroup* psGroup)
{
	if (TestKernalRuns(psGroup->szName))
	{
		psGroup->fTest(psKernal);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65Kernal(void)
{
	STestKernal	sKernal;
	size		i;

	BeginTests();
	DataMemoryInit();  //The machines' XML.

	sKernal.cBoot.Init(HKI_Boot);
	sKernal.cOS.Init(HKI_OS);
	TestKernalStartCache();
	if (TestKernalBuild(&sKernal))
	{
		TEST_PART_BEGIN("TestHCP65Kernal");
		for (i = 0; i < TEST_KERNAL_GROUPS; i++)
		{
			TEST_PART(TestKernalGroup(&sKernal, &gasTestKernalGroups[i]));
		}
		TestKernalEndTime();
	}
	sKernal.cOS.Kill();
	sKernal.cBoot.Kill();

	DataMemoryKill();
	TestStatistics();
}

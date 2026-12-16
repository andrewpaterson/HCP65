#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BaseLib/FatImageFile.h"
#include "BaseLib/FileUtil.h"
#include "BaseLib/TextFile.h"
#include "BaseLib/Timer.h"
#include "HCP65Lib/HCP65Blitter.h"
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65Coprocessor.h"
#include "HCP65Lib/HCP65DebugTarget.h"
#include "ThreadLib/SharedMemoryChannel.h"
#include "EmulatorDebugLib/DebugServer.h"
#include "EmulatorDebugLib/DebugClient.h"
#include "TestLib/Assert.h"
#include "HCP65CoprocessorBuilder.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"


//////////////////////////////////////////////////////////////////////////
//
// A coprocessor program (szProject) built, with the maths tables or not,
// and written to szFile, as the IDE writes one.
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalMakeCoprocessorImage(const char* szProject, const char* szFile, bool bMathTables)
{
	CHCP65CoprocessorBuilder	cBuilder;
	CFileUtil					cFileUtil;
	CChars						szKey;
	bool						bResult;
	int64						iStart;

	//Built already in this run (the build cache): its file copied.
	cFileUtil.TouchDir(TEST_HCP65_OUTPUT);
	szKey.Init("coprocessor ")->Append(szProject)->Append(bMathTables ? " tables" : "");
	if (TestKernalCacheFetch(szKey.Text(), ".cop", szFile) || (TestKernalCacheClaim(szKey.Text(), ".cop") && TestKernalCacheFetch(szKey.Text(), ".cop", szFile)))
	{
		szKey.Kill();
		return true;
	}

	cBuilder.Init();
	iStart = GetDebugMicroseconds();
	bResult = cBuilder.Build(TEST_HCP65_COMMON, TEST_HCP65_LIBRARIES, szProject, bMathTables);
	TestKernalBuilt(iStart);
	AssertString("", cBuilder.GetErrors());
	if (bResult)
	{
		bResult = cBuilder.Write(szFile);
		if (bResult)
		{
			TestKernalCacheStore(szFile, szKey.Text(), ".cop");
		}
	}
	TestKernalCacheRelease(szKey.Text());
	szKey.Kill();
	cBuilder.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Copies the blank SD card image to szCard and puts the host program
// (szHost, a project in Programs) on it as szHostPath, the coprocessor
// programs as \coproc.cop (CoprocTest) and \coprocmaths.cop (CoprocMaths,
// with the maths tables), the maths tables (\OS\Math) and the driver
// (HCP65/Drivers/CoprocessorBoard) as \OS\Drivers\COPROC.DRV; and
// szProgram's coprocessor program as szProgramPath, if there is one, and
// the driver szDriver as szDriverPath, if there is one.
//
//////////////////////////////////////////////////////////////////////////
bool TestKernalPutCoprocessorFiles(const char* szCard, const char* szHostPath, const char* szHost, const char* szProgram, const char* szProgramImage, const char* szProgramPath, const char* szDriver, const char* szDriverPath)
{
	if (!TestKernalCopyBlankCard(szCard))
	{
		return false;
	}
	if (!TestKernalPutExe(szCard, szHostPath, szHost, NULL, HCP65_EXE_DEFAULT_HEAP, false))
	{
		return false;
	}
	if (!TestKernalMakeCoprocessorImage(TEST_HCP65_COPROC_PROGRAM, TEST_HCP65_COPROC_IMAGE, false) || !FatPutDiskFileOnImage(szCard, TEST_HCP65_COPROC_IMAGE_PATH, TEST_HCP65_COPROC_IMAGE))
	{
		return false;
	}
	if (!TestKernalMakeCoprocessorImage(TEST_HCP65_COPROC_MATHS, TEST_HCP65_COPROC_MATHS_IMAGE, true) || !FatPutDiskFileOnImage(szCard, TEST_HCP65_COPROC_MATHS_PATH, TEST_HCP65_COPROC_MATHS_IMAGE) || !TestKernalPutTables(szCard))
	{
		return false;
	}
	if (szProgram && (!TestKernalMakeCoprocessorImage(szProgram, szProgramImage, false) || !FatPutDiskFileOnImage(szCard, szProgramPath, szProgramImage)))
	{
		return false;
	}
	if (szDriver && !TestKernalPutDriver(szCard, szDriverPath, szDriver))
	{
		return false;
	}
	return TestKernalPutDriver(szCard, TEST_HCP65_COPROC_DRIVER_PATH, TEST_HCP65_COPROC_DRIVER);
}


//////////////////////////////////////////////////////////////////////////
//
// The boards szMachine describes, plugged into pcHCP65, but with szCard in
// the place of the card it names (another test's: the template's and the
// debug test's share Machines/Coprocessor.xml with
// TestHCP65KernalCoprocessor).  The machine is read from a copy written
// beside szCard, so a group that runs alone (a part) boots with no card
// but its own.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalPlugInCard(CTestMainboard* pcMainboard, CHCP65* pcHCP65, const char* szMachine, const char* szCard)
{
	CTextFile	cFile;
	CFileUtil	cFileUtil;
	CChars		szText;
	CChars		szName;
	CChars		szCopy;
	size		iCard;
	size		iFile;
	size		iEnd;
	bool		bResult;

	cFile.Init();
	bResult = cFile.Read(szMachine);
	AssertTrue(bResult);
	szText.Init(cFile.Text());
	cFile.Kill();
	iCard = szText.Find("<Card ");
	iFile = (iCard != ARRAY_ELEMENT_NOT_FOUND) ? szText.Find(iCard, "File=\"") : ARRAY_ELEMENT_NOT_FOUND;
	iEnd = (iFile != ARRAY_ELEMENT_NOT_FOUND) ? szText.Find(iFile + 6, '"') : ARRAY_ELEMENT_NOT_FOUND;
	AssertTrue(iEnd != ARRAY_ELEMENT_NOT_FOUND);
	if (iEnd == ARRAY_ELEMENT_NOT_FOUND)
	{
		szText.Kill();
		return false;
	}

	szName.Init();
	cFileUtil.GetFileName(&szName, szCard);
	szText.Remove(iFile + 6, iEnd);
	szText.Insert(iFile + 6, szName.Text());
	cFileUtil.RemoveExtension(&szName);
	szName.Append(".xml");
	szCopy.Init(szCard);
	cFileUtil.RemoveLastFromPath(&szCopy);
	cFileUtil.AppendToPath(&szCopy, szName.Text());
	szName.Kill();
	cFile.Init(szText.Text());
	szText.Kill();
	bResult = cFile.Write(szCopy.Text());
	AssertTrue(bResult);
	cFile.Kill();

	if (bResult)
	{
		bResult = TestKernalPlugIn(pcMainboard, pcHCP65, szCopy.Text());
	}
	szCopy.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Boots the kernal ROM, at the real board's 25MHz, with the SD Card Board
// holding szCard (its files put by TestKernalPutCoprocessorFiles) and a
// Coprocessor Board with iFitted coprocessors (szMachine), and runs the
// host program szHostPath as the start up program (with szProgram's
// coprocessor program on the card too, if there is one, and the driver
// szDriver for the board in iDriverSocket): it exits 0 if all it
// checks was as it should be.  The driver was loaded from the card, and
// when the host has ended every coprocessor is stopped, its memory the
// driver's, with no interrupt.  With uiCopied szDriver is a Blitter
// Board's, which has copied that many bytes or more: nothing else on these
// machines uses it but the Coprocessor Board's driver.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalRunCoprocessorHost(STestKernal* psKernal, const char* szCard, const char* szHostPath, const char* szHost, const char* szMachine, int iFitted, const char* szProgram = NULL, const char* szProgramImage = NULL, const char* szProgramPath = NULL, const char* szDriver = NULL, const char* szDriverPath = NULL, int iDriverSocket = -1, uint64 uiCopied = 0)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65CoprocessorBoard*	pcBoard;
	CHCP65DebugPort*		pcPort;
	STestKernalStatus		sStatus;
	uint8*					puiRAM;
	uint32					uiStatus;
	int						i;

	if (!TestKernalPutCoprocessorFiles(szCard, szHostPath, szHost, szProgram, szProgramImage, szProgramPath, szDriver, szDriverPath))
	{
		AssertTrue(false);
		return;
	}

	TestKernalSetStartUp(szCard, szHostPath, 0, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugInCard(&cMainboard, &cHCP65, szMachine, szCard))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	pcBoard = (CHCP65CoprocessorBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_COPROC_SOCKET, HCP65_COPROCESSOR_BOARD_NAME);
	AssertInt(iFitted, pcBoard->NumFitted());
	pcPort = cHCP65.GetDebugPort();
	TestKernalStart(&cHCP65, psKernal);

	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);
		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("coprocessor run %d: state %d, exit %d, process $%02X, PC $%06X\n", i, sStatus.uiState, sStatus.uiExitCode, cHCP65.GetProcessID(), cHCP65.GetMPU()->GetProgramAddress());
			fflush(stdout);
		}
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}

	//The host did what it checks.
	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);

	//The driver was loaded from the card for the board.
	AssertInt(0, sStatus.uiBadDevices);
	AssertInt(0, sStatus.uiDriverError);
	AssertInt((1 << TEST_HCP65_COPROC_SOCKET) | (szDriver ? (1 << iDriverSocket) : 0), sStatus.uiLoadedDrivers);
	AssertSize(szDriver ? 2 : 1, pcPort->NumDrivers());
	for (i = 0; (i < (int)pcPort->NumDrivers()) && (strcmp(pcPort->GetDriver(i)->szName, TEST_HCP65_COPROC_DRIVER_PATH) != 0); i++)
	{
	}
	AssertTrue(i < (int)pcPort->NumDrivers());

	if (uiCopied != 0)
	{
		AssertTrue(((CHCP65BlitterBoard*)TestKernalBoard(&cMainboard, iDriverSocket, HCP65_BLITTER_NAME))->NumBytesCopied() >= uiCopied);
		AssertFalse(cHCP65.IsContention());
	}

	//Closed: all stopped, their memory the driver's, and no interrupt.
	for (i = 0; i < iFitted; i++)
	{
		AssertFalse(pcBoard->IsRunning(i));
		AssertTrue(pcBoard->HasAccess(i));
		AssertFalse(pcBoard->IsInterruptSet(i));
	}
	AssertFalse(pcBoard->IsInterrupting());

	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Two coprocessors.  CoprocHost.cpp, as \coprochost.exe, runs coproc.cop
// on both through UserLib's CCoprocessor and COPROC.DRV:
//  - Two units open, each reset; a third isn't fitted.
//  - Loads that fail: no such file, an executable (no header) and the
//    wrong job block version.
//  - Loaded by the driver and the kernal (COPROCESSOR_BOARD_LOAD), run
//    until it is ready (STARTED), stopped and its job block checked.
//  - A job each, side by side (a read while one runs is refused),
//    finished and read back: the product, one job done and its data
//    loaded; a second job for coprocessor 0, which stays resident.
//  - Coprocessor 0's memory mapped into the host (COPROCESSOR_BOARD_MAP):
//    its job block and product read in place and written, Run refused
//    while mapped, and its next job run once unmapped.
//  - An unknown command fails with the program's error.
//  - coprocmaths.cop, built with the maths tables, on coprocessor 0: its
//    header asks for them, the driver copies them in, and its floats,
//    multiplies and heap (below the tables) are as they should be.
//  - A wait with no touch to come times out.
//  - Coprocessor 1 left running, both closed: the driver resets them.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalCoprocessor(STestKernal* psKernal)
{
	TestKernalRunCoprocessorHost(psKernal, TEST_HCP65_COPROC_CARD_IMAGE, TEST_HCP65_COPROC_HOST_PATH, TEST_HCP65_COPROC_HOST, TEST_HCP65_COPROC_MACHINE, 2);
}


//////////////////////////////////////////////////////////////////////////
//
// CoprocessorPlan.txt's first milestone: four coprocessors.
// CoprocMatrix.cpp, as \coprocmatrix.exe, loads coproc.cop on all four,
// gives each A, B and a quarter of C's rows, runs them side by side,
// puts C together from their bands and checks it against the product it
// works out itself; twice, the program staying loaded.  The machine has a
// Blitter Board, which makes COPROC.DRV's copies of A, B and C (the other
// tests' machines have none: the processor makes them).
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalCoprocessorMatrix(STestKernal* psKernal)
{
	TestKernalRunCoprocessorHost(psKernal, TEST_HCP65_COPROC_MATRIX_CARD_IMAGE, TEST_HCP65_COPROC_MATRIX_PATH, TEST_HCP65_COPROC_MATRIX, TEST_HCP65_COPROC_MATRIX_MACHINE, 4, NULL, NULL, NULL,
		TEST_HCP65_BLITTER_DRIVER, TEST_HCP65_BLITTER_DRIVER_PATH, TEST_HCP65_COPROC_MATRIX_BLITTER_SOCKET, TEST_HCP65_COPROC_MATRIX_COPIED);
}


//////////////////////////////////////////////////////////////////////////
//
// The Coprocessor Board shared by several programs (Kernal/
// BlitterSharingPlan.txt part B): CoprocShare.cpp, as \share.exe, starts
// copies of itself and exits with the checks that failed
// (SHARE_FAILED_*).  On the Small Mainboard (argument 0) and on Mainboard
// Full (argument 1) with both programs on MPU1, or one there and one on
// MPU0:
//  - A coprocessor one program has open is refused to another.
//  - While one waits for a coprocessor another loads the board's next
//    one and runs a job on it, and another asks MPU0 for a file's size.
//  - A program ended in its wait gives its coprocessor back.
//  - Two that allocate three at once: one has them and the other none.
//    With two boards, two have four each.
//  - Programs opening boards at once are given different handles.
//  - A coprocessor's memory is mapped into a program on each processor
//    and goes with its last handle or its program.
// Each check's line is printed if one failed, or with
// TEST_HCP65_VERBOSE.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalCoprocessorShareFull(STestKernal* psKernal, const char* szMachine, const char* szStartUp)
{
	FILE*	pfFile;
	char	szLine[256];
	uint16	uiFailed;

	if (!TestKernalPutCoprocessorFiles(TEST_HCP65_COPROC_SHARE_CARD_IMAGE, TEST_HCP65_COPROC_SHARE_PATH, TEST_HCP65_COPROC_SHARE, NULL, NULL, NULL, TEST_HCP65_UART_DRIVER, TEST_HCP65_UART_DRIVER_PATH) ||
		!TestKernalPutDriver(TEST_HCP65_COPROC_SHARE_CARD_IMAGE, TEST_HCP65_VIA_DRIVER_PATH, TEST_HCP65_VIA_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_COPROC_SHARE_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!FatPutFileOnImage(TEST_HCP65_COPROC_SHARE_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)szStartUp, strlen(szStartUp)))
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
	uiFailed = TestKernalRunFull(psKernal, szMachine, pfFile, TEST_HCP65_COPROC_SHARE_RUNS, NULL);
	if ((uiFailed != 0) || getenv("TEST_HCP65_VERBOSE"))
	{
		rewind(pfFile);
		while (fgets(szLine, sizeof(szLine), pfFile))
		{
			printf("%s", szLine);
		}
		fflush(stdout);
	}
	fclose(pfFile);
	AssertIntHex(0, uiFailed);
}


void TestHCP65KernalCoprocessorShare(STestKernal* psKernal)
{
	TestKernalCoprocessorShareFull(psKernal, TEST_HCP65_COPROC_SHARE_MACHINE, TEST_HCP65_COPROC_SHARE_PATH " 1\r\nconsole uart\r\n");
	TestKernalCoprocessorShareFull(psKernal, TEST_HCP65_COPROC_SHARE_TWO_MACHINE, TEST_HCP65_COPROC_SHARE_PATH " 2\r\nconsole uart\r\n");
	TestKernalRunCoprocessorHost(psKernal, TEST_HCP65_COPROC_SHARE_SMALL_IMAGE, TEST_HCP65_COPROC_SHARE_PATH, TEST_HCP65_COPROC_SHARE, TEST_HCP65_COPROC_MACHINE, 2);
}


//////////////////////////////////////////////////////////////////////////
//
// HCP65/Templates/Coprocessor, the coprocessor program template: its
// host, Host.cpp as \host.exe, loads squares.cop (Squares.cpp) into a
// coprocessor, gives it a job and checks its squares.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalCoprocessorTemplate(STestKernal* psKernal)
{
	TestKernalRunCoprocessorHost(psKernal, TEST_HCP65_COPROC_TEMPLATE_CARD_IMAGE, TEST_HCP65_COPROC_TEMPLATE_HOST_PATH, TEST_HCP65_COPROC_TEMPLATE_HOST, TEST_HCP65_COPROC_MACHINE, 2, TEST_HCP65_COPROC_TEMPLATE_PROGRAM, TEST_HCP65_COPROC_TEMPLATE_IMAGE, TEST_HCP65_COPROC_TEMPLATE_PATH);
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's and drivers' use (CoprocessorPlan.txt B9): the VIA
// Board's driver is the test's (CoprocKernalDriver.cpp), and
// CoprocKernalHost.cpp, as \coprockernal.exe, asks it to use coprocessor
// 1.  While the program has it the kernal's open is refused; free, the
// driver opens it, loads coproc.cop, maps it (a kernel pointer), writes
// a multiply in place, runs it and checks the product, and closes it;
// then the program can open it again.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalCoprocessorKernal(STestKernal* psKernal)
{
	TestKernalRunCoprocessorHost(psKernal, TEST_HCP65_COPROC_KERNAL_CARD_IMAGE, TEST_HCP65_COPROC_KERNAL_HOST_PATH, TEST_HCP65_COPROC_KERNAL_HOST, TEST_HCP65_COPROC_KERNAL_MACHINE, 2, NULL, NULL, NULL, TEST_HCP65_COPROC_KERNAL_DRIVER, TEST_HCP65_VIA_DRIVER_PATH, TEST_HCP65_COPROC_KERNAL_VIA_SOCKET);
}


//////////////////////////////////////////////////////////////////////////
//
// Ticks the server and polls the client until it has stopped once more,
// going on past the stops for a process started or a driver loaded (not
// a program given a coprocessor).  False if it didn't stop.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalCoprocessorDebugWait(CDebugServer* pcServer, CDebugClient* pcClient)
{
	size	uiStops;
	int		i;

	uiStops = pcClient->NumStops() + 1;
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		pcServer->Tick(TEST_UART_RUN_CYCLES);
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
// A coprocessor program debugged (CoprocessorPlan.txt D3 and D6): the
// template's host, through a debug server as the IDE runs it, on the
// two coprocessor machine.  The welcome lists the coprocessors.  When
// COPROC.DRV loads squares.cop on coprocessor 0 the run stops
// (DS_Program), with its file told; a breakpoint at its main, in its
// space, stops the computer there as coprocessor 0's stop, its registers
// its own; a step of it stops one instruction on, as its; the run goes
// on to the host's end, its squares right, and closing the unit tells
// that it runs nothing.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalCoprocessorDebug(STestKernal* psKernal)
{
	CHCP65						cHCP65;
	CTestMainboard				cMainboard;
	CHCP65CoprocessorBoard*		pcBoard;
	CHCP65SDCard*				pcSDCard;
	CHCP65DebugTarget			cTarget;
	CSharedMemoryChannel		cServerChannel;
	CSharedMemoryChannel		cClientChannel;
	CDebugServer				cServer;
	CDebugClient				cClient;
	CHCP65CoprocessorBuilder	cBuilder;
	STestKernalStatus			sStatus;
	int64						iMain;
	uint32						uiSpace;
	uint32						uiStatus;
	size						uiChanges;
	int							i;

	cBuilder.Init();
	AssertTrue(cBuilder.Build(TEST_HCP65_COMMON, TEST_HCP65_LIBRARIES, TEST_HCP65_COPROC_TEMPLATE_PROGRAM));
	iMain = 0;
	AssertTrue(cBuilder.GetSymbol("_main", &iMain));
	cBuilder.Kill();
	if (!TestKernalPutCoprocessorFiles(TEST_HCP65_COPROC_DEBUG_CARD_IMAGE, TEST_HCP65_COPROC_TEMPLATE_HOST_PATH, TEST_HCP65_COPROC_TEMPLATE_HOST, TEST_HCP65_COPROC_TEMPLATE_PROGRAM, TEST_HCP65_COPROC_TEMPLATE_IMAGE, TEST_HCP65_COPROC_TEMPLATE_PATH, NULL, NULL) || (iMain == 0))
	{
		AssertTrue(false);
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_COPROC_DEBUG_CARD_IMAGE, TEST_HCP65_COPROC_TEMPLATE_HOST_PATH, 0, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugInCard(&cMainboard, &cHCP65, TEST_HCP65_COPROC_MACHINE, TEST_HCP65_COPROC_DEBUG_CARD_IMAGE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	pcBoard = (CHCP65CoprocessorBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_COPROC_SOCKET, HCP65_COPROCESSOR_BOARD_NAME);
	TestKernalStart(&cHCP65, psKernal);
	cTarget.Init(&cHCP65);
	cServerChannel.Init();
	cClientChannel.Init();
	AssertTrue(cServerChannel.Create("TestHCP65KernalCoprocDebug"));
	AssertTrue(cClientChannel.Connect("TestHCP65KernalCoprocDebug"));
	cServer.Init(&cServerChannel, &cTarget);
	cClient.Init(&cClientChannel);
	AssertTrue(cClient.Hello());
	AssertTrue(TestKernalCoprocessorDebugWait(&cServer, &cClient));
	AssertInt(DS_Start, cClient.GetStopReason());

	//The welcome: the CPU and the two coprocessors, each its own space; neither runs a program yet.
	AssertTrue(cClient.HasProcessors());
	AssertSize(3, cClient.NumProcessors());
	AssertString("Coprocessor 0", cClient.GetProcessorTitle(1));
	AssertString("Coprocessor 1", cClient.GetProcessorTitle(2));
	uiSpace = cClient.GetProcessorSpace(1);
	AssertInt(3, uiSpace);
	AssertString("", cClient.GetProgram(1));

	//squares.cop loaded on coprocessor 0: the run stops before it runs, told which program.
	uiChanges = cClient.NumProgramChanges();
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalCoprocessorDebugWait(&cServer, &cClient));
	AssertInt(DS_Program, cClient.GetStopReason());
	AssertInt(DEBUG_PROCESSOR_MAIN, cClient.GetStopProcessor());
	AssertString(TEST_HCP65_COPROC_TEMPLATE_PATH, cClient.GetProgram(1));
	AssertString("", cClient.GetProgram(2));
	AssertTrue(cClient.NumProgramChanges() > uiChanges);
	AssertFalse(pcBoard->IsRunning(0));

	//A breakpoint at its main, in its space: the computer stops there, as its stop.
	AssertTrue(cClient.AddBreakpoint((uint32)iMain, true, uiSpace));
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalCoprocessorDebugWait(&cServer, &cClient));
	AssertInt(DS_Breakpoint, cClient.GetStopReason());
	AssertInt(1, cClient.GetStopProcessor());
	AssertIntHex((uint32)iMain, cClient.GetStopAddress());
	AssertInt(1, cClient.GetRegistersProcessor());
	AssertIntHex((uint32)iMain & 0xFFFF, (uint32)cClient.GetRegisterValue(DW65C816R_PC));
	AssertIntHex((uint32)iMain, pcBoard->GetMPU(0)->GetProgramAddress());

	//A step of it: one of its instructions on, as its stop.
	AssertTrue(cClient.RemoveBreakpoint((uint32)iMain, uiSpace));
	AssertTrue(cClient.Step(1, 1));
	AssertTrue(TestKernalCoprocessorDebugWait(&cServer, &cClient));
	AssertInt(DS_Step, cClient.GetStopReason());
	AssertInt(1, cClient.GetStopProcessor());
	AssertTrue(cClient.GetStopAddress() != (uint32)iMain);
	AssertIntHex(pcBoard->GetMPU(0)->GetProgramAddress(), cClient.GetStopAddress());

	//On to the end: the host's squares right, and the unit closed runs nothing.
	AssertTrue(cClient.Continue());
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		cServer.Tick(TEST_UART_RUN_CYCLES);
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
	cClient.Poll(1);
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(0, sStatus.uiExitCode);
	AssertString("", cClient.GetProgram(1));

	cClient.Kill();
	cServer.Kill();
	cClientChannel.Kill();
	cServerChannel.Kill();
	cTarget.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}

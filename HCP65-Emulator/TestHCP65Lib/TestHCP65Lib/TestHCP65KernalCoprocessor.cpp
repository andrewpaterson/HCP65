#include <stdio.h>
#include <stdlib.h>
#include "BaseLib/FatImageFile.h"
#include "BaseLib/FileUtil.h"
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65Coprocessor.h"
#include "TestLib/Assert.h"
#include "HCP65CoprocessorBuilder.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"


//////////////////////////////////////////////////////////////////////////
//
// coproc.cop (CoprocTest) built as a coprocessor program and flattened
// into Output/coproc.bin, as a coprocessor's memory holds it from 0: the
// host loads that until CCoprocessor::Load (CoprocessorPlan.txt C5) reads
// a .cop itself.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalMakeCoprocessorImage(void)
{
	CHCP65CoprocessorBuilder	cBuilder;
	CFileUtil					cFileUtil;
	FILE*						pf;
	bool						bResult;

	cBuilder.Init();
	bResult = cBuilder.Build(TEST_HCP65_COMMON, TEST_HCP65_LIBRARIES, TEST_HCP65_COPROC_PROGRAM);
	AssertString("", cBuilder.GetErrors());
	if (bResult)
	{
		cFileUtil.TouchDir(TEST_HCP65_OUTPUT);
		pf = fopen(TEST_HCP65_COPROC_IMAGE, "wb");
		bResult = pf && (fwrite(cBuilder.GetFlat(), 1, cBuilder.GetFlatSize(), pf) == cBuilder.GetFlatSize());
		if (pf)
		{
			fclose(pf);
		}
	}
	cBuilder.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Copies the blank SD card image to Output/CoprocCard.img and puts the
// host program (Programs/CoprocHost) on it as \coprochost.exe, the
// coprocessor program flattened as \coproc.bin and the driver
// (HCP65/Drivers/CoprocessorBoard) as \OS\Drivers\COPROC.DRV.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalPutCoprocessorFiles(void)
{
	if (!TestKernalCopyBlankCard(TEST_HCP65_COPROC_CARD_IMAGE))
	{
		return false;
	}
	if (!TestKernalPutExe(TEST_HCP65_COPROC_CARD_IMAGE, TEST_HCP65_COPROC_HOST_PATH, TEST_HCP65_COPROC_HOST, NULL, HCP65_EXE_DEFAULT_HEAP, false))
	{
		return false;
	}
	if (!TestKernalMakeCoprocessorImage() || !FatPutDiskFileOnImage(TEST_HCP65_COPROC_CARD_IMAGE, TEST_HCP65_COPROC_IMAGE_PATH, TEST_HCP65_COPROC_IMAGE))
	{
		return false;
	}
	return TestKernalPutDriver(TEST_HCP65_COPROC_CARD_IMAGE, TEST_HCP65_COPROC_DRIVER_PATH, TEST_HCP65_COPROC_DRIVER);
}


//////////////////////////////////////////////////////////////////////////
//
// Boots the kernal ROM, at the real board's 25MHz, with the SD Card Board
// (holding Output/CoprocCard.img) and a Coprocessor Board with two
// coprocessors.  CoprocHost.cpp, as \coprochost.exe, runs coproc.cop on
// both through COPROC.DRV and exits 0 if it all did what it should:
//  - Two units open, each reset; a third isn't fitted.
//  - The image written to each through the window, its header read: the
//    magic, the job block's address and LOADED.
//  - Run, each touches once when ready (STARTED); a read while it runs
//    is refused; Wait wakes on its interrupt; Stop.
//  - A job each, run, waited for, stopped and read back: the product, one
//    job done and its data loaded; a second job for coprocessor 0, which
//    stays resident: two done.
//  - A wait with no touch to come times out.
//  - Coprocessor 1 left running, both closed: the driver resets them.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalCoprocessor(STestKernal* psKernal)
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

	if (!TestKernalPutCoprocessorFiles())
	{
		AssertTrue(false);
		return;
	}

	TestKernalSetStartUp(TEST_HCP65_COPROC_CARD_IMAGE, TEST_HCP65_COPROC_HOST_PATH, 0, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_COPROC_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	pcBoard = (CHCP65CoprocessorBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_COPROC_SOCKET, HCP65_COPROCESSOR_BOARD_NAME);
	AssertInt(2, pcBoard->NumFitted());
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

	//coprochost.exe did what CoprocHost.cpp checks.
	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);

	//The driver was loaded from the card for the board.
	AssertInt(0, sStatus.uiBadDevices);
	AssertInt(0, sStatus.uiDriverError);
	AssertInt(1 << TEST_HCP65_COPROC_SOCKET, sStatus.uiLoadedDrivers);
	AssertSize(1, pcPort->NumDrivers());
	AssertString(TEST_HCP65_COPROC_DRIVER_PATH, pcPort->GetDriver(0)->szName);

	//Closed: both stopped, their memory the driver's, and no interrupt.
	for (i = 0; i < 2; i++)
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

#include <stdio.h>
#include <stdlib.h>
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65VIA.h"
#include "TestLib/Assert.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"


//////////////////////////////////////////////////////////////////////////
//
// Copies the blank SD card image to Output/VIACard.img and puts the VIA
// Board's test program (HCP65/VIATest) on it as \viatest.exe and its driver
// (HCP65/Drivers/VIABoard) as \OS\Drivers\VIA.DRV.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalPutVIAFiles(void)
{
	if (!TestKernalCopyBlankCard(TEST_HCP65_VIA_CARD_IMAGE))
	{
		return false;
	}
	if (!TestKernalPutExe(TEST_HCP65_VIA_CARD_IMAGE, TEST_HCP65_VIA_PROGRAM_PATH, TEST_HCP65_VIA_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false))
	{
		return false;
	}
	return TestKernalPutDriver(TEST_HCP65_VIA_CARD_IMAGE, TEST_HCP65_VIA_DRIVER_PATH, TEST_HCP65_VIA_DRIVER);
}


//////////////////////////////////////////////////////////////////////////
//
// Boots the kernal ROM, at the real board's 25MHz, with the SD Card Board
// (holding Output/VIACard.img) and a VIA Board with breakouts 0 and 2,
// whose lines the test plays.  VIATest.cpp, as \viatest.exe, checks the
// driver and exits 0 if it all did what it should:
//  - The board has eight units; only the four fitted open, and the driver
//    refuses what it doesn't take, writing IER among them.
//  - XJ's port B reads the $C3 the test drives; AB's port A drives it
//    inverted.
//  - A wait for AB's one shot T1 ends when it times out; a second times
//    out.
//  - A wait for XJ's CA1 ends when the test takes CA1 low, which it does
//    once the wait has turned CA1's interrupt on.
//  - A child process (viatest.exe again) can't open XJ but can open CD; it
//    drives CD's port B with $A5 and exits without closing it.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalVIA(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CHCP65VIABoard*		pcVIA;
	CHCP65DebugPort*	pcPort;
	CHCP65VIA*			pcAB;
	CHCP65VIA*			pcCD;
	CHCP65VIA*			pcXJ;
	STestKernalStatus	sStatus;
	uint8*				puiRAM;
	uint32				uiStatus;
	int					i;
	bool				bDropped;

	if (!TestKernalPutVIAFiles())
	{
		return;
	}

	//viatest.exe's argument is 0: it is the parent.
	TestKernalSetStartUp(TEST_HCP65_VIA_CARD_IMAGE, TEST_HCP65_VIA_PROGRAM_PATH, 0, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_VIA_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	pcVIA = (CHCP65VIABoard*)TestKernalBoard(&cMainboard, TEST_HCP65_VIA_SOCKET, HCP65_VIA_BOARD_NAME);
	AssertInt(4, pcVIA->NumVIAs());
	pcPort = cHCP65.GetDebugPort();
	pcAB = pcVIA->GetVIA(0);
	pcCD = pcVIA->GetVIA(1);
	pcXJ = pcVIA->GetVIA(4);
	pcXJ->HostDrivePortA(0x77, 0xFF);
	pcXJ->HostDrivePortB(0xC3, 0xFF);
	TestKernalStart(&cHCP65, psKernal);

	bDropped = false;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);

		//XJ's CA1 goes low once the driver has turned its interrupt on for viatest.exe's wait.
		if (!bDropped && (pcXJ->Read(HCP65_VIA_IER) & HCP65_VIA_INT_CA1))
		{
			pcXJ->HostSetCA1(false);
			bDropped = true;
			cHCP65.UpdateInterrupts();
		}

		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("via run %d: state %d, exit %d, process $%02X, PC $%06X\n", i, sStatus.uiState, sStatus.uiExitCode, cHCP65.GetProcessID(), cHCP65.GetMPU()->GetProgramAddress());
			fflush(stdout);
		}
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}

	//viatest.exe did what VIATest.cpp checks.
	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertTrue(bDropped);

	//The driver was loaded from the card for the VIA Board.
	AssertInt((1 << TEST_HCP65_SD_SOCKET) | (1 << TEST_HCP65_VIA_SOCKET) | (1 << TEST_HCP65_MEMORY_SOCKET), sStatus.uiDevices);
	AssertInt(0, sStatus.uiBadDevices);
	AssertInt(0, sStatus.uiDriverError);
	AssertInt(1 << TEST_HCP65_VIA_SOCKET, sStatus.uiLoadedDrivers);
	AssertSize(1, pcPort->NumDrivers());
	AssertString(TEST_HCP65_VIA_DRIVER_PATH, pcPort->GetDriver(0)->szName);
	AssertInt(TEST_HCP65_VIA_SOCKET, pcPort->GetDriver(0)->uiSlot);

	//Closed, the VIAs are as reset leaves them, every pin an input, and their bus holders keep what was driven: AB's
	//port A $3C, and CD's port B $A5 from the child, which the kernal closed.
	AssertInt(0, pcAB->Read(HCP65_VIA_DDRA));
	AssertInt(0x3C, pcAB->GetPortA());
	AssertInt(0, pcCD->Read(HCP65_VIA_DDRB));
	AssertInt(0xA5, pcCD->GetPortB());
	AssertInt(0x80, pcXJ->Read(HCP65_VIA_IER));
	AssertFalse(pcVIA->IsInterrupting());

	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}

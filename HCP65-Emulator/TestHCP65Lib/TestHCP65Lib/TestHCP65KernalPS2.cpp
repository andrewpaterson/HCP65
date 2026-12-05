#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65PS2Keyboard.h"
#include "TestLib/Assert.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"


//////////////////////////////////////////////////////////////////////////
//
// Copies the blank SD card image to Output/PS2Card.img and puts the PS2
// Board's test program (HCP65/PS2Test) on it as \ps2test.exe and its driver
// (HCP65/Drivers/PS2Board) as \OS\Drivers\PS2.DRV.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalPutPS2Files(void)
{
	if (!TestKernalCopyBlankCard(TEST_HCP65_PS2_CARD_IMAGE))
	{
		return false;
	}
	if (!TestKernalPutExe(TEST_HCP65_PS2_CARD_IMAGE, TEST_HCP65_PS2_PROGRAM_PATH, TEST_HCP65_PS2_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false))
	{
		return false;
	}
	return TestKernalPutDriver(TEST_HCP65_PS2_CARD_IMAGE, TEST_HCP65_PS2_DRIVER_PATH, TEST_HCP65_PS2_DRIVER);
}


//////////////////////////////////////////////////////////////////////////
//
// Boots the kernal ROM, at the real board's 25MHz, with the SD Card Board
// (holding Output/PS2Card.img) and the PS2 Board with a keyboard in port
// 1 and nothing in port 2.  PS2Test.cpp, as \ps2test.exe, checks the driver
// and exits 0 if it all did what it should:
//  - Both ports open, and the driver refuses what it doesn't take.
//  - A byte sent to port 2 fails: nothing clocks it in.
//  - The keyboard is reset (FA AA), disabled, has its Num Lock LED set,
//    is identified (FA AB 83) and enabled, each answer read on its own,
//    with nothing of the sends' clocks among them.
//  - Then the test presses A and Cursor Up, which arrive as their scan
//    codes.
//  - A child process (ps2test.exe again) can't open port 1 but can open port
//    2, and exits without closing it.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalPS2(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CHCP65PS2Board*		pcPS2;
	CHCP65PS2Keyboard	cKeyboard;
	CHCP65DebugPort*	pcPort;
	STestKernalStatus	sStatus;
	uint8*				puiRAM;
	uint32				uiStatus;
	int					i;
	bool				bPressed;

	if (!TestKernalPutPS2Files())
	{
		return;
	}

	//ps2test.exe's argument is 0: it is the parent.
	TestKernalSetStartUp(TEST_HCP65_PS2_CARD_IMAGE, TEST_HCP65_PS2_PROGRAM_PATH, 0, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_PS2_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_HCP65_PS2_SOCKET, HCP65_PS2_BOARD_NAME);
	pcPort = cHCP65.GetDebugPort();
	cKeyboard.Init();
	cKeyboard.Attach(pcPS2->GetPort(0));
	pcPS2->GetPort(1)->SetPlugged(false);
	TestKernalStart(&cHCP65, psKernal);

	bPressed = false;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);

		//The keys go once ps2test.exe has the keyboard scanning again with Num Lock's LED on.
		if (!bPressed && cKeyboard.IsScanning() && (cKeyboard.GetLEDs() == HCP65_PS2_KEYBOARD_LED_NUM))
		{
			AssertTrue(cKeyboard.Key("A", true));
			AssertTrue(cKeyboard.Key("A", false));
			AssertTrue(cKeyboard.Key("Cursor Up", true));
			AssertTrue(cKeyboard.Key("Cursor Up", false));
			bPressed = true;
		}

		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("ps2 run %d: state %d, exit %d, process $%02X, PC $%06X\n", i, sStatus.uiState, sStatus.uiExitCode, cHCP65.GetProcessID(), cHCP65.GetMPU()->GetProgramAddress());
			fflush(stdout);
		}
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}

	//ps2test.exe did what PS2Test.cpp checks.
	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertTrue(bPressed);

	//The driver was loaded from the card for the PS2 Board.
	AssertInt((1 << TEST_HCP65_SD_SOCKET) | (1 << TEST_HCP65_PS2_SOCKET) | (1 << TEST_HCP65_MEMORY_SOCKET), sStatus.uiDevices);
	AssertInt(0, sStatus.uiBadDevices);
	AssertInt(0, sStatus.uiDriverError);
	AssertInt(1 << TEST_HCP65_PS2_SOCKET, sStatus.uiLoadedDrivers);
	AssertSize(1, pcPort->NumDrivers());
	AssertString(TEST_HCP65_PS2_DRIVER_PATH, pcPort->GetDriver(0)->szName);

	//Every byte the driver sent was clocked in whole, and its lines were let go.
	AssertLong(0, (int64)pcPS2->GetPort(0)->NumErrors());
	AssertInt(HCP65_PS2_KEYBOARD_LED_NUM, cKeyboard.GetLEDs());
	AssertTrue(pcPS2->GetPort(0)->IsClockHigh());
	AssertTrue(pcPS2->GetPort(0)->IsDataHigh());
	AssertTrue(pcPS2->GetPort(1)->IsClockHigh());

	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}

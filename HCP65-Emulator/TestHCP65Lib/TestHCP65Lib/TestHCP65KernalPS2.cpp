#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65PS2Keyboard.h"
#include "HCP65Lib/HCP65PS2Mouse.h"
#include "HCP65Lib/HCP65Video.h"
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
	if (!TestKernalPutDriver(TEST_HCP65_PS2_CARD_IMAGE, TEST_HCP65_PS2_DRIVER_PATH, TEST_HCP65_PS2_DRIVER))
	{
		return false;
	}
	return TestKernalPutDriver(TEST_HCP65_PS2_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER);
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


//////////////////////////////////////////////////////////////////////////
//
// The PS2 test's machine again, with a keyboard in port 1 and a mouse in
// port 2, and ps2test.exe run with PS2_TEST_MOUSE (PS2Test.cpp's
// PS2TestMouse), which starts the mouse with UserLib's PS2MouseStart and
// adds up what PS2MouseRead gives it:
//  - The keyboard doesn't start as a mouse.
//  - The mouse starts with its wheel (four byte packets).
//  - Once it is enabled the test moves it further than a packet says,
//    with a button down and the wheel turned; once those packets have
//    gone it sends a packet that says it overflowed, moved 100 each way,
//    which PS2MouseRead drops; then it changes the buttons and moves it
//    back a little.  The sums and the buttons arrive, without the dropped
//    packet's.
//  - Then the program starts it again for the driver's events
//    (PS2TestMouseEvents): once it says so the test presses the left
//    button moving it, moves it twice, lets the button go moving it and
//    turns the wheel, a packet each; once it says so again it sends
//    TEST_HCP65_FULL_PACKETS packets, each a step down with the right
//    button pressed or let go.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalMouse(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CHCP65PS2Board*		pcPS2;
	CHCP65PS2Keyboard	cKeyboard;
	CHCP65PS2Mouse		cMouse;
	STestKernalStatus	sStatus;
	uint8*				puiRAM;
	uint32				uiStatus;
	uint64				uiPackets;
	int					iStep;
	int					iFull;
	int					i;

	if (!TestKernalPutPS2Files())
	{
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_PS2_CARD_IMAGE, TEST_HCP65_PS2_PROGRAM_PATH, TEST_HCP65_PS2_MOUSE_ARGUMENT, &uiStatus);
	iFull = 0;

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
	cKeyboard.Init();
	cKeyboard.Attach(pcPS2->GetPort(0));
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	TestKernalStart(&cHCP65, psKernal);

	iStep = 0;
	uiPackets = 0;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);

		if ((iStep == 0) && cMouse.IsEnabled() && cMouse.HasWheel())
		{
			//700 across is three packets.
			cMouse.Move(700, -300);
			cMouse.Button(HCP65_PS2_MOUSE_LEFT, true);
			cMouse.Wheel(-3);
			uiPackets = cMouse.NumPackets();
			iStep = 1;
		}
		else if ((iStep == 1) && (cMouse.NumPackets() >= uiPackets + 3))
		{
			cMouse.Move(100, 100);
			cMouse.Overflow();
			uiPackets = cMouse.NumPackets();
			iStep = 2;
		}
		else if ((iStep == 2) && (cMouse.NumPackets() >= uiPackets + 1))
		{
			cMouse.Button(HCP65_PS2_MOUSE_LEFT, false);
			cMouse.Button(HCP65_PS2_MOUSE_RIGHT, true);
			cMouse.Move(-40, 25);
			cMouse.Wheel(1);
			iStep = 3;
		}

		//The driver's events: a packet at a time, each once the last has gone.
		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if ((iStep == 3) && (sStatus.uiUserValue == TEST_HCP65_PS2_EVENTS_READY) && cMouse.IsEnabled())
		{
			//The right button, held since the first part, is let go: the driver starts with none down.
			cMouse.Button(HCP65_PS2_MOUSE_RIGHT, false);
			cMouse.Button(HCP65_PS2_MOUSE_LEFT, true);
			cMouse.Move(30, 0);
			uiPackets = cMouse.NumPackets();
			iStep = 4;
		}
		else if ((iStep >= 4) && (iStep <= 7) && (cMouse.NumPackets() > uiPackets))
		{
			if (iStep == 4)
			{
				cMouse.Move(4, 4);
			}
			else if (iStep == 5)
			{
				cMouse.Move(2, 2);
			}
			else if (iStep == 6)
			{
				cMouse.Button(HCP65_PS2_MOUSE_LEFT, false);
				cMouse.Move(0, -100);
			}
			else
			{
				cMouse.Wheel(2);
			}
			uiPackets = cMouse.NumPackets();
			iStep++;
		}
		else if ((iStep == 8) && (sStatus.uiUserValue == TEST_HCP65_PS2_FULL_READY))
		{
			iFull = 0;
			uiPackets = cMouse.NumPackets() - 1;
			iStep = 9;
		}
		if ((iStep == 9) && (cMouse.NumPackets() > uiPackets))
		{
			if (iFull == TEST_HCP65_FULL_PACKETS)
			{
				iStep = 10;
			}
			else
			{
				cMouse.Button(HCP65_PS2_MOUSE_RIGHT, (iFull & 1) == 0);
				cMouse.Move(0, 1);
				uiPackets = cMouse.NumPackets();
				iFull++;
			}
		}

		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("mouse run %d: state %d, exit %d, step %d, packets %d\n", i, sStatus.uiState, sStatus.uiExitCode, iStep, (int)cMouse.NumPackets());
			fflush(stdout);
		}
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}

	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertInt(10, iStep);

	//The mouse was left enabled with its wheel, at the 100 packets a second the driver's start ends on, and sent five
	//packets the first time (three for the first move, the overflowed one and one for the second), five the second
	//and then the packets that filled the events.
	AssertTrue(cMouse.IsEnabled());
	AssertTrue(cMouse.HasWheel());
	AssertInt(100, cMouse.GetSampleRate());
	AssertLong(5 + 5 + TEST_HCP65_FULL_PACKETS, (int64)cMouse.NumPackets());
	AssertLong(0, (int64)pcPS2->GetPort(1)->NumErrors());
	AssertTrue(pcPS2->GetPort(1)->IsClockHigh());
	AssertTrue(pcPS2->GetPort(1)->IsDataHigh());

	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's pointer: the PS2 Board with a mouse in port 2, and the
// Video Board.  PS2Test.cpp, as \ps2test.exe with PS2_TEST_POINTER,
// checks the pointer's calls (PS2TestPointer) and exits 0 if they did
// what they should.  Once it says so (KernalPutValue) the test presses
// the left button moving the mouse 30 across and 20 up, then moves it
// 1000 across, which is four packets, then 1 down, which the program
// waits for; once it says so again it lets the button go moving it 5 and
// 5.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalPointer(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CHCP65PS2Board*		pcPS2;
	CHCP65PS2Mouse		cMouse;
	STestKernalStatus	sStatus;
	uint8*				puiRAM;
	uint32				uiStatus;
	uint64				uiPackets;
	int					iStep;
	int					i;

	if (!TestKernalPutPS2Files())
	{
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_PS2_CARD_IMAGE, TEST_HCP65_PS2_PROGRAM_PATH, TEST_HCP65_POINTER_ARGUMENT, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_POINTER_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_VIDEO_SOCKET, HCP65_VIDEO_BOARD_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_HCP65_PS2_SOCKET, HCP65_PS2_BOARD_NAME);
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	TestKernalStart(&cHCP65, psKernal);

	iStep = 0;
	uiPackets = 0;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);

		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if ((iStep == 0) && (sStatus.uiUserValue == TEST_HCP65_POINTER_MOVE) && cMouse.IsEnabled())
		{
			cMouse.Button(HCP65_PS2_MOUSE_LEFT, true);
			cMouse.Move(30, -20);
			uiPackets = cMouse.NumPackets();
			iStep = 1;
		}
		else if ((iStep == 1) && (cMouse.NumPackets() > uiPackets))
		{
			cMouse.Move(1000, 0);
			uiPackets = cMouse.NumPackets();
			iStep = 2;
		}
		else if ((iStep == 2) && (cMouse.NumPackets() >= uiPackets + 4))
		{
			cMouse.Move(0, 1);
			iStep = 3;
		}
		else if ((iStep == 3) && (sStatus.uiUserValue == TEST_HCP65_POINTER_AGAIN))
		{
			cMouse.Button(HCP65_PS2_MOUSE_LEFT, false);
			cMouse.Move(5, 5);
			iStep = 4;
		}

		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("pointer run %d: state %d, exit %d, step %d, packets %d\n", i, sStatus.uiState, sStatus.uiExitCode, iStep, (int)cMouse.NumPackets());
			fflush(stdout);
		}
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}

	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertInt(4, iStep);

	//A packet for the first move, four for the second's 1000 across, one for the step down and one for the last.
	AssertTrue(cMouse.IsEnabled());
	AssertTrue(cMouse.HasWheel());
	AssertLong(1 + 4 + 1 + 1, (int64)cMouse.NumPackets());
	AssertLong(0, (int64)pcPS2->GetPort(1)->NumErrors());

	cMouse.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}

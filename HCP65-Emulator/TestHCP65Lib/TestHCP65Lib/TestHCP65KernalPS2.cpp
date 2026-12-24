#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65PS2Keyboard.h"
#include "HCP65Lib/HCP65PS2Mouse.h"
#include "HCP65Lib/HCP65Video.h"
#include "HCP65Lib/HCP65Machine.h"
#include "TestLib/Assert.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"
#include "TestHCP65KernalCopies.h"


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
// Boots the kernal ROM, at the real board's 20MHz, with the SD Card Board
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
// PS2TestMouse), which starts the mouse with HCP65/User's PS2MouseStart and
// adds up what PS2MouseRead gives it:
//  - The mouse is plugged in once the program says so: at boot the
//    kernal would take it for its pointer, and the program couldn't open
//    the port.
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
	pcPS2->GetPort(1)->SetPlugged(false);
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
		if (sStatus.uiUserValue == TEST_HCP65_PS2_PLUG)
		{
			pcPS2->GetPort(1)->SetPlugged(true);
		}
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
// what they should.  The mouse is plugged in once the program says so,
// so the kernal doesn't take the port at boot: the program can open it,
// and the kernal starts the pointer when the program asks.  Once it says so (KernalPutValue) the test presses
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
	pcPS2->GetPort(1)->SetPlugged(false);
	TestKernalStart(&cHCP65, psKernal);

	iStep = 0;
	uiPackets = 0;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);

		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if (sStatus.uiUserValue == TEST_HCP65_PS2_PLUG)
		{
			pcPS2->GetPort(1)->SetPlugged(true);
		}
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



//The kernal's arrow (VideoBoardPointer.cpp's) and PS2Test's pointer image (its gauiPS2TestImage): what isn't a space
//is drawn, a 9 as index 9.
static const char*	gaszTestPointerArrow[] = { "#       ", "##      ", "#o#     ", "#oo#    ", "#ooo#   ", "#oooo#  ", "#ooooo# ", "#oooooo#", "#ooo####", "#o#oo#  ", "## #oo# ", "    ##  " };
static const char*	gaszTestPointerImage[] = { "99  ", "9999", " 99 " };


//////////////////////////////////////////////////////////////////////////
//
// Whether the frame shown is PS2Test's background but for the pointer,
// drawn from aszRows (iWidth by iHeight) with its top left at (iLeft,
// iTop) and cut at the picture's edges, in palette 0; NULL for none.
// False while the board is in the blank, when the kernal may have the
// frame shown.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalPointerDrawnIs(CHCP65VideoBoard* pcVideo, const char** aszRows, int iWidth, int iHeight, int iLeft, int iTop)
{
	uint8*	puiIndices;
	uint8*	puiNumbers;
	char	c;
	int		iFrame;
	int		x;
	int		y;
	int		i;

	if (pcVideo->GetLine() >= 480)
	{
		return false;
	}
	iFrame = pcVideo->ShownFrame();
	puiIndices = pcVideo->GetChip(iFrame, 0);
	puiNumbers = pcVideo->GetChip(iFrame, 1);
	for (y = 0; y < 480; y++)
	{
		for (x = 0; x < 640; x++)
		{
			c = ' ';
			if (aszRows && (x >= iLeft) && (x < iLeft + iWidth) && (y >= iTop) && (y < iTop + iHeight))
			{
				c = aszRows[y - iTop][x - iLeft];
			}
			i = y * 640 + x;
			if (c == ' ')
			{
				if ((puiIndices[i] != TEST_HCP65_DRAWN_BACKGROUND) || (puiNumbers[i] != TEST_HCP65_DRAWN_PALETTE))
				{
					return false;
				}
			}
			else if ((puiNumbers[i] != 0) || (puiIndices[i] == TEST_HCP65_DRAWN_BACKGROUND) || ((c == '9') && (puiIndices[i] != 9)))
			{
				return false;
			}
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal drawing its pointer: PS2Test's PS2TestDrawn on the Pointer
// machine.  At each value it puts, the frame shown must come to have the
// pointer where it should be and nothing else (it is drawn in it at the
// vertical blanks, without the program flipping), and then the mouse is
// moved, which the program waits for.  Memory Frame never changes while
// a line is shown in the steps the program doesn't flip, so the kernal
// gave the frame back before the blank ended; and the most lines it held
// it in a blank, in cycles, is printed with TEST_HCP65_TIMES.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalPointerDrawn(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CHCP65PS2Board*		pcPS2;
	CHCP65VideoBoard*	pcVideo;
	CHCP65PS2Mouse		cMouse;
	STestKernalStatus	sStatus;
	uint8*				puiRAM;
	uint32				uiStatus;
	uint32				uiChanges;
	uint32				uiChangesAfter;
	uint64				uiFrames;
	int					iStep;
	int					i;
	bool				bLook;

	if (!TestKernalPutPS2Files())
	{
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_PS2_CARD_IMAGE, TEST_HCP65_PS2_PROGRAM_PATH, TEST_HCP65_DRAWN_ARGUMENT, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_POINTER_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_VIDEO_SOCKET, HCP65_VIDEO_BOARD_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_HCP65_PS2_SOCKET, HCP65_PS2_BOARD_NAME);
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	TestKernalStart(&cHCP65, psKernal);

	iStep = 0;
	uiFrames = 0;
	uiChanges = 0;
	uiChangesAfter = 1;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);

		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		bLook = pcVideo->NumFrames() != uiFrames;
		if (bLook)
		{
			uiFrames = pcVideo->NumFrames();
		}
		if (bLook && (iStep == 0) && (sStatus.uiUserValue == TEST_HCP65_DRAWN_SHOWN) && TestKernalPointerDrawnIs(pcVideo, gaszTestPointerArrow, 8, 12, 320, 240))
		{
			uiChanges = pcVideo->GetShownFrameChanges();
			cMouse.Move(40, 30);
			iStep = 1;
		}
		else if (bLook && (iStep == 1) && TestKernalPointerDrawnIs(pcVideo, gaszTestPointerArrow, 8, 12, 360, 270))
		{
			cMouse.Move(1, 0);
			iStep = 2;
		}
		else if (bLook && (iStep == 2) && (sStatus.uiUserValue == TEST_HCP65_DRAWN_IMAGE) && TestKernalPointerDrawnIs(pcVideo, gaszTestPointerImage, 4, 3, 360, 269))
		{
			uiChangesAfter = pcVideo->GetShownFrameChanges();
			cMouse.Move(0, 1);
			iStep = 3;
		}
		else if (bLook && (iStep == 3) && (sStatus.uiUserValue == TEST_HCP65_DRAWN_FLIPPED) && TestKernalPointerDrawnIs(pcVideo, gaszTestPointerImage, 4, 3, 360, 270))
		{
			//Past the corner by less than a packet, and the other corner next: a move adds to what the mouse hasn't sent of
			//the last, so the pointer must only be there once it has sent it all.
			cMouse.Move(-400, -300);
			iStep = 4;
		}
		else if (bLook && (iStep == 4) && TestKernalPointerDrawnIs(pcVideo, gaszTestPointerImage, 4, 3, -1, -1))
		{
			cMouse.Move(700, 500);
			iStep = 5;
		}
		else if (bLook && (iStep == 5) && TestKernalPointerDrawnIs(pcVideo, gaszTestPointerImage, 4, 3, 638, 478))
		{
			cMouse.Move(-339, -229);
			iStep = 6;
		}
		else if (bLook && (iStep == 6) && (sStatus.uiUserValue == TEST_HCP65_DRAWN_HIDDEN) && TestKernalPointerDrawnIs(pcVideo, NULL, 0, 0, 0, 0))
		{
			cMouse.Move(0, 1);
			iStep = 7;
		}
		else if (bLook && (iStep == 7) && (sStatus.uiUserValue == TEST_HCP65_DRAWN_AGAIN) && TestKernalPointerDrawnIs(pcVideo, NULL, 0, 0, 0, 0))
		{
			cMouse.Move(0, 1);
			iStep = 8;
		}
		else if (bLook && (iStep == 8) && (sStatus.uiUserValue == TEST_HCP65_DRAWN_ARROW) && TestKernalPointerDrawnIs(pcVideo, gaszTestPointerArrow, 8, 12, 300, 252))
		{
			cMouse.Move(0, 1);
			iStep = 9;
		}

		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("pointer drawn run %d: state %d, exit %d, step %d, value 0x%X, line %d\n", i, sStatus.uiState, sStatus.uiExitCode, iStep, sStatus.uiUserValue, pcVideo->GetLine());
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
	AssertInt(9, iStep);
	AssertInt(uiChanges, uiChangesAfter);
	AssertTrue(pcVideo->GetMostCyclesAway() > 0);
	if (getenv("TEST_HCP65_TIMES"))
	{
		printf("PointerDrawn: the kernal held the frame shown for at most %d cycles of a blank.\n", (int)pcVideo->GetMostCyclesAway());
	}

	cMouse.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The emulator keeping the kernal's pointer under the host's: PS2Test's
// PS2TestFollow on the Pointer machine, the mouse following the kernal's
// pointer as the emulator's does (CHCP65PS2Mouse::Follow, the HCP65's
// debug port).  The test only points (CHCP65PS2Mouse::Point, as the host's
// pointer moves), and the frame shown must come to have the pointer there:
// from the middle; from the top left, where the mouse moved it while it
// was hidden; and after text and a mode, the mouse having moved it 50 past
// the point while it was hidden.  Seen there, the test points a pixel on,
// which the program waits for.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalPointerFollow(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CHCP65PS2Board*		pcPS2;
	CHCP65VideoBoard*	pcVideo;
	CHCP65PS2Mouse		cMouse;
	STestKernalStatus	sStatus;
	uint8*				puiRAM;
	uint32				uiStatus;
	uint64				uiFrames;
	int					iStep;
	int					iPlaceX;
	int					iPlaceY;
	int					i;
	uint8				uiTaken;
	bool				bLook;
	bool				bPlace;

	if (!TestKernalPutPS2Files())
	{
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_PS2_CARD_IMAGE, TEST_HCP65_PS2_PROGRAM_PATH, TEST_HCP65_FOLLOW_ARGUMENT, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_POINTER_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_VIDEO_SOCKET, HCP65_VIDEO_BOARD_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_HCP65_PS2_SOCKET, HCP65_PS2_BOARD_NAME);
	cMouse.Init();
	cMouse.Follow(cHCP65.GetDebugPort());
	cMouse.Attach(pcPS2->GetPort(1));
	TestKernalStart(&cHCP65, psKernal);

	iStep = 0;
	uiFrames = 0;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);

		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		bLook = pcVideo->NumFrames() != uiFrames;
		if (bLook)
		{
			uiFrames = pcVideo->NumFrames();
		}
		if (bLook && (iStep == 0) && (sStatus.uiUserValue == TEST_HCP65_FOLLOW_SHOWN) && TestKernalPointerDrawnIs(pcVideo, gaszTestPointerArrow, 8, 12, 320, 240))
		{
			cMouse.Point(100, 80);
			iStep = 1;
		}
		else if (bLook && (iStep == 1) && TestKernalPointerDrawnIs(pcVideo, gaszTestPointerArrow, 8, 12, 100, 80))
		{
			cMouse.Point(110, 85);
			cMouse.Point(130, 90);
			iStep = 2;
		}
		else if (bLook && (iStep == 2) && (sStatus.uiUserValue == TEST_HCP65_FOLLOW_HIDDEN) && TestKernalPointerDrawnIs(pcVideo, NULL, 0, 0, 0, 0))
		{
			cMouse.Move(-1000, -1000);
			iStep = 3;
		}
		else if (bLook && (iStep == 3) && (sStatus.uiUserValue == TEST_HCP65_FOLLOW_EDGE) && TestKernalPointerDrawnIs(pcVideo, gaszTestPointerArrow, 8, 12, 130, 90))
		{
			cMouse.Point(131, 90);
			iStep = 4;
		}
		else if (bLook && (iStep == 4) && (sStatus.uiUserValue == TEST_HCP65_FOLLOW_AGAIN) && TestKernalPointerDrawnIs(pcVideo, NULL, 0, 0, 0, 0))
		{
			AssertFalse(cHCP65.GetDebugPort()->IsPointerShown());
			cMouse.Move(50, 0);
			cMouse.Point(201, 150);
			iStep = 5;
		}
		else if (bLook && (iStep == 5) && (sStatus.uiUserValue == TEST_HCP65_FOLLOW_SHOWN_AGAIN) && TestKernalPointerDrawnIs(pcVideo, gaszTestPointerArrow, 8, 12, 201, 150))
		{
			AssertTrue(cHCP65.GetDebugPort()->IsPointerShown());
			cMouse.Point(202, 150);
			iStep = 6;
		}

		if (getenv("TEST_HCP65_VERBOSE"))
		{
			iPlaceX = -1;
			iPlaceY = -1;
			uiTaken = 0;
			bPlace = cHCP65.GetDebugPort()->GetPointerPlace(&iPlaceX, &iPlaceY, &uiTaken);
			printf("pointer follow run %d: state %d, exit %d, step %d, value 0x%X, pointer %s at %d, %d, %d taken, %d sent\n", i, sStatus.uiState, sStatus.uiExitCode, iStep,
				   sStatus.uiUserValue, bPlace ? "shown" : "hidden", iPlaceX, iPlaceY, uiTaken, (int)cMouse.NumPackets());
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
	AssertInt(6, iStep);

	cMouse.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// TestHCP65KernalPointerFull's watch: at each value a program puts (MPU1's
// or MPU0's), the frame shown must come to have the pointer where it
// should be, or none, and then the mouse is moved, which the program
// waits for.
//
//////////////////////////////////////////////////////////////////////////
class CTestKernalPointerFull : public CTestKernalFullWatch
{
public:
	CHCP65*				mpacHCP65;
	CHCP65VideoBoard*	mpcVideo;
	CHCP65PS2Mouse		mcMouse;
	uint64				muiFrames;
	int					miStep;

	void	Init(void);
	void	Kill(void);
	void	Attach(CHCP65Mainboard* pcMainboard, CHCP65* pacHCP65) override;
	void	Run(CHCP65Machine* pcMachine, uint64 uiCycles) override;
	void	Detach(void) override;
	void	Look(void);
};


void CTestKernalPointerFull::Init(void)
{
	mpacHCP65 = NULL;
	mpcVideo = NULL;
	mcMouse.Init();
	muiFrames = 0;
	miStep = 0;
}


void CTestKernalPointerFull::Kill(void)
{
	mcMouse.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The mouse in MPU0's PS2 Board's port 2.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalPointerFull::Attach(CHCP65Mainboard* pcMainboard, CHCP65* pacHCP65)
{
	CHCP65PS2Board*	pcPS2;

	mpacHCP65 = pacHCP65;
	AssertString(HCP65_VIDEO_BOARD_NAME, pcMainboard->GetBoardType(TEST_HCP65_POINTER_FULL_VIDEO, 0));
	AssertString(HCP65_PS2_BOARD_NAME, pcMainboard->GetBoardType(TEST_HCP65_POINTER_FULL_PS2, 0));
	mpcVideo = (CHCP65VideoBoard*)pcMainboard->GetBoard(TEST_HCP65_POINTER_FULL_VIDEO, 0);
	pcPS2 = (CHCP65PS2Board*)pcMainboard->GetBoard(TEST_HCP65_POINTER_FULL_PS2, 0);
	mcMouse.Attach(pcPS2->GetPort(1));
}


//////////////////////////////////////////////////////////////////////////
//
// The mouse is taken out of its port before the mainboard, which holds
// the port, is killed.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalPointerFull::Detach(void)
{
	mcMouse.Detach();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalPointerFull::Run(CHCP65Machine* pcMachine, uint64 uiCycles)
{
	uint64	uiEnd;

	uiEnd = pcMachine->NumCycles() + uiCycles;
	while ((pcMachine->NumCycles() < uiEnd) && !mpacHCP65[0].IsStopped())
	{
		pcMachine->Run(TEST_UART_RUN_CYCLES / 10);
		if (mpcVideo->NumFrames() != muiFrames)
		{
			muiFrames = mpcVideo->NumFrames();
			Look();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU1's program shows the arrow in the middle: the test clicks moving it
// 10 and 5; it follows, and the test moves it 2 more; MPU0's has the
// picture once MPU1's has ended, with no pointer: the test lets go moving
// it 5 and 5; and MPU0's shows the arrow there.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalPointerFull::Look(void)
{
	uint16	uiMPU0;
	uint16	uiMPU1;

	uiMPU0 = TestKernalCopiesUserValue(&mpacHCP65[0]);
	uiMPU1 = TestKernalCopiesUserValue(&mpacHCP65[1]);
	if ((miStep == 0) && (uiMPU1 == TEST_HCP65_POINTER_FULL_SHOWN) && TestKernalPointerDrawnIs(mpcVideo, gaszTestPointerArrow, 8, 12, 320, 240))
	{
		mcMouse.Button(HCP65_PS2_MOUSE_LEFT, true);
		mcMouse.Move(10, 5);
		miStep = 1;
	}
	else if ((miStep == 1) && (uiMPU1 == TEST_HCP65_POINTER_FULL_LEAVE) && TestKernalPointerDrawnIs(mpcVideo, gaszTestPointerArrow, 8, 12, 330, 245))
	{
		mcMouse.Move(2, 0);
		miStep = 2;
	}
	else if ((miStep == 2) && (uiMPU0 == TEST_HCP65_POINTER_FULL_HIDDEN) && TestKernalPointerDrawnIs(mpcVideo, NULL, 0, 0, 0, 0))
	{
		mcMouse.Button(HCP65_PS2_MOUSE_LEFT, false);
		mcMouse.Move(5, 5);
		miStep = 3;
	}
	else if ((miStep == 3) && (uiMPU0 == TEST_HCP65_POINTER_FULL_AGAIN) && TestKernalPointerDrawnIs(mpcVideo, gaszTestPointerArrow, 8, 12, 337, 250))
	{
		mcMouse.Move(1, 0);
		miStep = 4;
	}
	if (getenv("TEST_HCP65_VERBOSE"))
	{
		printf("pointer full: step %d, MPU0 0x%X, MPU1 0x%X, line %d\n", miStep, uiMPU0, uiMPU1, mpcVideo->GetLine());
		fflush(stdout);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's pointer on Mainboard Full, and passed from one program to
// another: PS2Test's PS2TestFull on the PointerFull machine, MPU0 with
// the PS2 Board and the Video Board.  A program on MPU1, whose screen
// calls run on MPU0, starts the pointer, shows it and has a click where
// it was made; it ends with a move unread, and MPU0's program has the
// picture: the pointer where it was, hidden, and none of MPU1's program's
// events; the button let go, an event where it went; shown again
// (CTestKernalPointerFull's Look).
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalPointerFull(STestKernal* psKernal)
{
	CTestKernalPointerFull	cWatch;
	FILE*					pfConsole;
	uint32					uiStatus;

	if (!TestKernalCopyBlankCard(TEST_HCP65_POINTER_FULL_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_POINTER_FULL_CARD_IMAGE, TEST_HCP65_PS2_PROGRAM_PATH, TEST_HCP65_PS2_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_POINTER_FULL_CARD_IMAGE, TEST_HCP65_PS2_DRIVER_PATH, TEST_HCP65_PS2_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_POINTER_FULL_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_POINTER_FULL_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER))
	{
		AssertTrue(false);
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_POINTER_FULL_CARD_IMAGE, TEST_HCP65_PS2_PROGRAM_PATH, TEST_HCP65_POINTER_FULL_ARGUMENT, &uiStatus);
	pfConsole = tmpfile();
	AssertNotNull(pfConsole);
	if (!pfConsole)
	{
		return;
	}
	cWatch.Init();
	AssertInt(0, TestKernalRunFull(psKernal, TEST_HCP65_POINTER_FULL_MACHINE, pfConsole, TEST_HCP65_POINTER_FULL_RUNS, &cWatch));
	AssertInt(4, cWatch.miStep);
	cWatch.Kill();
	fclose(pfConsole);
}

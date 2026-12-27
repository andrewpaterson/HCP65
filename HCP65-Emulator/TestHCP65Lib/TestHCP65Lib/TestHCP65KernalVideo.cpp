#include <stdio.h>
#include <stdlib.h>
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65Video.h"
#include "TestLib/Assert.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"


//////////////////////////////////////////////////////////////////////////
//
// Copies the blank SD card image to Output/VideoCard.img and puts the
// Video Board's test program (HCP65/VideoTest) on it as \vidtest.exe and its
// driver (HCP65/Drivers/VideoBoard) as \OS\Drivers\VIDEO.DRV.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalPutVideoFiles(void)
{
	if (!TestKernalCopyBlankCard(TEST_HCP65_VIDEO_CARD_IMAGE))
	{
		return false;
	}
	if (!TestKernalPutExe(TEST_HCP65_VIDEO_CARD_IMAGE, TEST_HCP65_VIDEO_PROGRAM_PATH, TEST_HCP65_VIDEO_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false))
	{
		return false;
	}
	return TestKernalPutDriver(TEST_HCP65_VIDEO_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER);
}


//////////////////////////////////////////////////////////////////////////
//
// Boots the kernal ROM, at the real board's 20MHz, with the SD Card Board
// (holding Output/VideoCard.img), the Video Board and a Memory Board.
// VideoTest.cpp, as \vidtest.exe, checks the driver and exits 0 if it all did
// what it should, leaving 640x480 shown: the pixel at (x, y) is palette
// 0's colour (x + y) & $FF (red i, green 255 - i, blue $40), but row 0,
// palette 5's (red), and row 1, which the row table makes row 0 again.
// The card it writes is the one the emulator's Machines/Video.xml boots.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalVideo(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CHCP65VideoBoard*	pcVideo;
	CHCP65DebugPort*	pcPort;
	STestKernalStatus	sStatus;
	uint32*				puiFrame;
	uint32				uiStatus;
	uint32				uiWidth;
	uint32				uiHeight;
	uint32				uiExpected;
	uint32				uiWrong;
	uint32				x;
	uint32				y;
	uint8				uiIndex;
	uint8*				puiIndices;
	uint8*				puiNumbers;
	uint32				uiAt;
	int					i;

	if (!TestKernalPutVideoFiles())
	{
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_VIDEO_CARD_IMAGE, TEST_HCP65_VIDEO_PROGRAM_PATH, 0, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_VIDEO_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_VIDEO_SOCKET, HCP65_VIDEO_BOARD_NAME);
	pcPort = cHCP65.GetDebugPort();
	TestKernalStart(&cHCP65, psKernal);

	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);
		TestKernalReadStatus(cHCP65.GetMPURAM(), uiStatus, &sStatus);
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("video run %d: state %d, exit %d, PC $%06X, frames %d\n", i, sStatus.uiState, sStatus.uiExitCode, cHCP65.GetMPU()->GetProgramAddress(), (int)pcVideo->NumFrames());
			fflush(stdout);
		}
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}

	//vidtest.exe did what VideoTest.cpp checks, with the driver loaded from the card.
	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertInt((1 << TEST_HCP65_SD_SOCKET) | (1 << TEST_HCP65_VIDEO_SOCKET) | (1 << TEST_HCP65_MEMORY_SOCKET), sStatus.uiDevices);
	AssertInt(0, sStatus.uiDriverError);
	AssertInt(1 << TEST_HCP65_VIDEO_SOCKET, sStatus.uiLoadedDrivers);
	AssertSize(1, pcPort->NumDrivers());
	AssertString(TEST_HCP65_VIDEO_DRIVER_PATH, pcPort->GetDriver(0)->szName);

	//640x480 at 60Hz: 800 clocks a line, 525 lines, 25.175MHz.
	AssertLong(25175000, (int64)pcVideo->GetPixelClockRate());
	AssertInt(800, (int)pcVideo->GetLineLength());
	AssertInt(525, (int)pcVideo->GetFrameLines());
	AssertInt(2, (int)pcVideo->GetSignalDelay());

	//Palette 2 is SFTColours' but for the four colours vidtest.exe's palette record has from $A1: $A0 and $A5 are still
	//SFTColours' (red D0-D2, green D3-D5, blue D6-D7).
	AssertInt(0, pcVideo->Read(TEST_HCP65_VIDEO_RED + 2 * 256 + 0xA0));
	AssertInt(146, pcVideo->Read(TEST_HCP65_VIDEO_GREEN + 2 * 256 + 0xA0));
	AssertInt(170, pcVideo->Read(TEST_HCP65_VIDEO_BLUE + 2 * 256 + 0xA0));
	for (x = 0; x < 4; x++)
	{
		AssertInt((int)(0x10 + 0x10 * x), pcVideo->Read(TEST_HCP65_VIDEO_RED + 2 * 256 + 0xA1 + x));
		AssertInt((int)(0x11 + 0x10 * x), pcVideo->Read(TEST_HCP65_VIDEO_GREEN + 2 * 256 + 0xA1 + x));
		AssertInt((int)(0x12 + 0x10 * x), pcVideo->Read(TEST_HCP65_VIDEO_BLUE + 2 * 256 + 0xA1 + x));
	}
	AssertInt(182, pcVideo->Read(TEST_HCP65_VIDEO_RED + 2 * 256 + 0xA5));
	AssertInt(146, pcVideo->Read(TEST_HCP65_VIDEO_GREEN + 2 * 256 + 0xA5));
	AssertInt(170, pcVideo->Read(TEST_HCP65_VIDEO_BLUE + 2 * 256 + 0xA5));

	//The driver's ramp, which vidtest.exe had it load: palette 16's first entry is black, 127's last white, the direct
	//pixel of red 5, green 17 and blue 9 ($3625) is those levels' colour, and palette 15's last entry is vidtest.exe's.
	AssertInt(0x5A, pcVideo->Read(TEST_HCP65_VIDEO_RED + 0x0FFF));
	AssertInt(0, pcVideo->Read(TEST_HCP65_VIDEO_RED + 0x1000));
	AssertInt(0, pcVideo->Read(TEST_HCP65_VIDEO_GREEN + 0x1000));
	AssertInt(0, pcVideo->Read(TEST_HCP65_VIDEO_BLUE + 0x1000));
	AssertInt(0x29, pcVideo->Read(TEST_HCP65_VIDEO_RED + 0x3625));
	AssertInt(0x8C, pcVideo->Read(TEST_HCP65_VIDEO_GREEN + 0x3625));
	AssertInt(0x55, pcVideo->Read(TEST_HCP65_VIDEO_BLUE + 0x3625));
	AssertInt(0xFF, pcVideo->Read(TEST_HCP65_VIDEO_RED + 0x7FFF));
	AssertInt(0xFF, pcVideo->Read(TEST_HCP65_VIDEO_GREEN + 0x7FFF));
	AssertInt(0xFF, pcVideo->Read(TEST_HCP65_VIDEO_BLUE + 0x7FFF));

	//vidtest.exe left two images: the kernal took their handles back when it ended (each SKernalImage's first byte is
	//its process).
	for (i = 0; i < TEST_KERNAL_SCREEN_MAX_IMAGES; i++)
	{
		AssertInt(0, cHCP65.GetMPURAM()[psKernal->uiScreenImages + i * TEST_KERNAL_SCREEN_IMAGE_SIZE]);
	}

	//The frame vidtest.exe's images were blitted to: the opaque image at TEST_HCP65_VIDEO_IMAGES_X with its own palette
	//3, the transparent one 10 to its right with the set palette 4, and the SFT 20 to its right with 4 again (the image
	//before it didn't leave its own set).  Whichever frame it is, the other is the picture drawn after.
	puiIndices = NULL;
	puiNumbers = NULL;
	for (i = 0; i < 2; i++)
	{
		if (pcVideo->GetChip(i, 0)[TEST_HCP65_VIDEO_IMAGES_Y * 640 + TEST_HCP65_VIDEO_IMAGES_X] == 0x01)
		{
			puiIndices = pcVideo->GetChip(i, 0);
			puiNumbers = pcVideo->GetChip(i, 1);
		}
	}
	AssertTrue(puiIndices != NULL);
	if (puiIndices)
	{
		uiAt = TEST_HCP65_VIDEO_IMAGES_Y * 640 + TEST_HCP65_VIDEO_IMAGES_X;
		AssertInt(0x02, puiIndices[uiAt + 1]);
		AssertInt(3, puiNumbers[uiAt]);
		AssertInt(3, puiNumbers[uiAt + 3]);
		AssertInt(3, puiNumbers[uiAt + 2 * 640 + 3]);
		AssertInt(0xA1, puiIndices[uiAt + 10 + 1]);
		AssertInt(4, puiNumbers[uiAt + 10 + 1]);
		AssertInt(4, puiNumbers[uiAt + 2 * 640 + 10 + 3]);
		AssertInt(0x01, puiIndices[uiAt + 20]);
		AssertInt(4, puiNumbers[uiAt + 20]);
		AssertInt(4, puiNumbers[uiAt + 2 * 640 + 20 + 3]);
	}

	//Two more frames, so that the last is drawn after vidtest.exe's last change, then the picture.
	cHCP65.Run(2 * 800 * 525 + 1000);
	puiFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	AssertTrue(pcVideo->GetFrame(puiFrame, 640, 480, &uiWidth, &uiHeight));
	AssertInt(640, (int)uiWidth);
	AssertInt(480, (int)uiHeight);
	uiWrong = 0;
	for (y = 0; y < 480; y++)
	{
		for (x = 0; x < 640; x++)
		{
			if (y < 2)
			{
				uiExpected = 0xFFFF0000;
			}
			else
			{
				uiIndex = (uint8)(x + y);
				uiExpected = 0xFF000040 | ((uint32)uiIndex << 16) | ((uint32)(255 - uiIndex) << 8);
			}
			if (puiFrame[y * 640 + x] != uiExpected)
			{
				uiWrong++;
			}
		}
	}
	AssertInt(0, (int)uiWrong);
	free(puiFrame);

	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}

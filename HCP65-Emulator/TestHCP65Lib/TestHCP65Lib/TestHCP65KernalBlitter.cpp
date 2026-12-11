#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65Blitter.h"
#include "HCP65Lib/HCP65Graphics.h"
#include "HCP65Lib/HCP65Video.h"
#include "TestLib/Assert.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"


//////////////////////////////////////////////////////////////////////////
//
// The console's machine with a Blitter Board and a Graphics Board too
// (Machines/Blitter.xml).  The Graphics Board's driver is loaded from
// \OS\Drivers\GRAPHICS.DRV and enables it; vidtest.exe's scaled blits
// (run from the shell) are its copies.  The
// Blitter Board's is loaded from \OS\Drivers\BLITTER.DRV, and the copies that
// are long enough are the board's, not the processor's: the screen's and
// a row's clearing, and sprites' tiles.  The text and the picture are the
// same, and the processor never touches main memory while the board has
// it.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalBlitter(STestKernal* psKernal)
{
	STestConsole		sConsole;
	STestKernalStatus	sStatus;
	CHCP65SDCard*		pcSDCard;
	CHCP65BlitterBoard*	pcBlitter;
	CHCP65GraphicsBoard*	pcGraphics;
	CChars				szScreen;
	uint8*				puiStage;
	uint64				uiText;
	uint64				uiScaled;
	int					i;
	bool				bResult;

	AssertTrue(TestConsoleReadFont(sConsole.auiFont));
	if (!TestKernalPutSystemFiles() ||
		!TestKernalPutExe(TEST_HCP65_SYSTEM_CARD_IMAGE, TEST_HCP65_VIDTEST_PATH, TEST_HCP65_VIDEO_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false))
	{
		return;
	}
	sConsole.uiStatus = TEST_KERNAL_STATUS_ADDRESS;
	sConsole.puiFrame = (uint32*)malloc(1024 * 768 * sizeof(uint32));

	sConsole.cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&sConsole.cMainboard, &sConsole.cHCP65, TEST_HCP65_BLITTER_MACHINE))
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
	pcBlitter = (CHCP65BlitterBoard*)TestKernalBoard(&sConsole.cMainboard, TEST_HCP65_BLITTER_SOCKET, HCP65_BLITTER_NAME);
	pcGraphics = (CHCP65GraphicsBoard*)TestKernalBoard(&sConsole.cMainboard, TEST_HCP65_GRAPHICS_SOCKET, HCP65_GRAPHICS_NAME);
	sConsole.cKeyboard.Init();
	sConsole.cKeyboard.Attach(sConsole.pcPS2->GetPort(0));
	sConsole.pcPS2->GetPort(1)->SetPlugged(false);
	TestKernalStart(&sConsole.cHCP65, psKernal);

	//The boards' drivers are loaded and have enabled them.
	szScreen.Init();
	AssertTrue(TestConsoleRunUntil(&sConsole, TEST_HCP65_SHELL_BANNER "\n/ $\n", &szScreen));
	TestKernalReadStatus(sConsole.cHCP65.GetMPURAM(), sConsole.uiStatus, &sStatus);
	AssertInt((1 << TEST_HCP65_VIDEO_SOCKET) | (1 << TEST_HCP65_PS2_SOCKET) | (1 << TEST_HCP65_BLITTER_SOCKET) | (1 << TEST_HCP65_GRAPHICS_SOCKET), sStatus.uiLoadedDrivers);
	AssertInt(HCP65_BLITTER_FLAG_ENABLE, pcBlitter->Read(HCP65_BLITTER_REGISTERS + HCP65_BLITTER_FLAGS) & HCP65_BLITTER_FLAG_ENABLE);
	AssertInt(HCP65_BLITTER_FLAG_ENABLE, pcGraphics->Read(HCP65_BLITTER_REGISTERS + HCP65_BLITTER_FLAGS) & HCP65_BLITTER_FLAG_ENABLE);
	AssertFalse(pcGraphics->IsCopying());

	//The screen was cleared by the board, a line at a time (640 by 480 and a row more).  The banner's glyphs' runs are
	//too short for it: only a run of all eight pixels is the board's.
	uiText = pcBlitter->NumBytesCopied();
	AssertTrue(uiText >= 640 * 496);
	AssertTrue(uiText < 640 * 496 * 2 + 4096);

	//help twice scrolls the screen: each row that comes up is cleared by the board, sixteen lines of 640.
	for (i = 0; i < 2; i++)
	{
		TestConsoleType(&sConsole, "help\r");
		AssertTrue(TestConsoleRunUntil(&sConsole, TEST_HCP65_SHELL_HELP_END, &szScreen));
	}
	AssertTrue(pcBlitter->NumBytesCopied() > uiText + 10 * 16 * 640);
	uiText = pcBlitter->NumBytesCopied();

	//sprites' picture, drawn by the board: the stage is 640 by 400.
	puiStage = TestSpritesReadStage();
	AssertTrue(puiStage != NULL);
	TestConsoleSprites(&sConsole, puiStage, true);
	free(puiStage);
	AssertTrue(pcBlitter->NumBytesCopied() > uiText + 640 * 400);

	//sprites draws on, so the board may be in a copy at any moment (about one in two hundred): it ends it.
	for (i = 0; (i < 100) && pcBlitter->IsCopying(); i++)
	{
		sConsole.cHCP65.Run(100);
	}
	AssertFalse(pcBlitter->IsCopying());
	AssertFalse(sConsole.cHCP65.IsContention());
	TestConsoleType(&sConsole, "\x1B");
	AssertTrue(TestConsoleRunUntil(&sConsole, "/ $\n", &szScreen));

	AssertFalse(sConsole.cHCP65.IsStopped());

	//vidtest.exe with VIDEO_TEST_GRAPHICS: the screen's calls, images, and scaled and mirrored blits, which the Graphics
	//Board draws.  When it gives the picture back the console's text starts again from a clear screen, and the shell's
	//prompt is on it with nothing before it: it exited 0, or the shell would have said so.
	uiScaled = pcGraphics->NumBytesCopied();
	TestConsoleType(&sConsole, "vidtest 1\r");
	bResult = false;
	for (i = 0; (i < TEST_HCP65_SHELL_MAX_RUNS) && !bResult; i++)
	{
		sConsole.cHCP65.Run(TEST_UART_RUN_CYCLES);
		bResult = (pcGraphics->NumBytesCopied() > uiScaled + 100) && TestConsoleScreen(&sConsole, &szScreen) && (strstr(szScreen.Text(), "vidtest 1") == NULL) && (strstr(szScreen.Text(), "/ $") != NULL);
	}
	AssertTrue(bResult);
	for (i = 0; i < 50; i++)
	{
		sConsole.cHCP65.Run(TEST_UART_RUN_CYCLES);
	}
	AssertTrue(TestConsoleScreen(&sConsole, &szScreen));
	if (strncmp(szScreen.Text(), "/ $\n", 4) != 0)
	{
		printf("%s\n", szScreen.Text());
		fflush(stdout);
	}
	AssertTrue(strncmp(szScreen.Text(), "/ $\n", 4) == 0);
	AssertFalse(pcGraphics->IsCopying());

	//sprites ended with the picture and two palettes, which the kernal took back: vidtest.exe checks that the first it
	//is given is 1.  The window palette the driver loaded at vidtest.exe's last mode is still there, but where
	//the text's colours, entries 0 and $FF, have been written since: entry 1 is the theme's text colour and $49 the
	//fourth of the six colours between the editor's background and it.
	AssertInt(0xDF, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_RED + 1));
	AssertInt(0xE1, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_GREEN + 1));
	AssertInt(0xE5, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_BLUE + 1));
	AssertInt(0x8C, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_RED + 0x49));
	AssertInt(0x8E, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_GREEN + 0x49));
	AssertInt(0x91, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_BLUE + 0x49));

	//The theme's colours are entries 1 to 63 (the panel's is the fifth, a tool tip's border the last), then six colours
	//for each pair's edges: the first is the nearest the panel to text on it ($40), and the last but one the fifth
	//between the editor and the accent ($FE).
	AssertInt(0x2B, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_RED + 5));
	AssertInt(0x2D, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_GREEN + 5));
	AssertInt(0x30, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_BLUE + 5));
	AssertInt(0x43, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_RED + 63));
	AssertInt(0x45, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_RED + 0x40));
	AssertInt(0x47, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_GREEN + 0x40));
	AssertInt(0x4A, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_BLUE + 0x40));
	AssertInt(0x2E, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_RED + 0xFE));
	AssertInt(0x5C, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_GREEN + 0xFE));
	AssertInt(0xB5, sConsole.pcVideo->Read(TEST_HCP65_VIDEO_BLUE + 0xFE));
	AssertFalse(sConsole.cHCP65.IsContention());
	szScreen.Kill();
	sConsole.cKeyboard.Kill();
	free(sConsole.puiFrame);
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	sConsole.cHCP65.Kill();
	sConsole.cMainboard.Kill();
}

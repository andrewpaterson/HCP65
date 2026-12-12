#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65PS2Keyboard.h"
#include "HCP65Lib/HCP65PS2Mouse.h"
#include "HCP65Lib/HCP65Video.h"
#include "HCP65Lib/HCP65Graphics.h"
#include "BaseLib/FatImageFile.h"
#include "BaseLib/TextFile.h"
#include "AssemblerLib/AsmProfile.h"
#include "Assembler65Lib/Asm65ProfileRecorder.h"
#include "Assembler65Lib/Asm65ProfiledCore.h"
#include "ThreadLib/SharedMemoryChannel.h"
#include "EmulatorDebugLib/DebugServer.h"
#include "EmulatorDebugLib/DebugClient.h"
#include "HCP65Lib/HCP65DebugTarget.h"
#include "TestLib/Assert.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"
#include "TestWinHCP65.h"


#define TEST_WINDOW_WIDTH			320
#define TEST_WINDOW_HEIGHT			240
#define TEST_WINDOW_RUN_CYCLES		2000000
#define TEST_WINDOW_MAX_RUNS		4000
#define TEST_WINDOW_PANEL			5		//The window palette's entries (HCP65VideoBoard.h's VIDEO_WINDOW_COLOUR) for
#define TEST_WINDOW_BRIGHT_TEXT		3		//WindowLib's TC_Panel, TC_BrightText, TC_Editor and TC_Accent.
#define TEST_WINDOW_EDITOR			6
#define TEST_WINDOW_ACCENT			10
#define TEST_WINDOW_WARNING			14		//TC_Warning: the theme's colour nearest the test's orange.
#define TEST_WINDOW_VIEW			0x5657		//WindowTest.cpp's WINDOW_TEST_VIEW,
#define TEST_WINDOW_VIEW_WIDTH		128			//its view's size
#define TEST_WINDOW_VIEW_HEIGHT		96
#define TEST_WINDOW_VIEW_CHANGE_X	200			//and the line past which it changes the frame.
#define TEST_WINDOW_LEND			0x4C45		//WindowTest.cpp's WINDOW_TEST_LEND.
#define TEST_WINDOW_GUARD			0x4755		//WindowTest.cpp's WINDOW_TEST_GUARD.
#define TEST_WINDOW_GUARD_RUNS		200
#define TEST_WINDOW_TEXT			0x5458		//WindowTest.cpp's WINDOW_TEST_TEXT.
#define TEST_WINDOW_FILES			0x4649		//WindowTest.cpp's WINDOW_TEST_FILES,
#define TEST_WINDOW_FILES_RUNS		2000		//which reads TEST_WIN_HCP65_MANY_GLYPHS glyphs.
#define TEST_WINDOW_LONG_BYTES		70000		//WindowTest.cpp's WINDOW_TEST_LONG_THEME's bytes past the theme's.
#define TEST_WINDOW_MANY_FILE		TestKernalOutput("WindowMany.font65")
#define TEST_WINDOW_LONG_FILE		TestKernalOutput("WindowLong.theme")
#define TEST_WINDOW_TEXT_MAX_RUNS	8000		//The font is read and the theme and the devices made first.
#define TEST_WINDOW_STAGES			7			//WindowTest.cpp's WINDOW_TEST_STAGE_*, and one.
#define TEST_WINDOW_TEXT_ROWS		100
#define TEST_WINDOW_TEXT_DRAWN		200			//Pixels of a label and a field, at least.
#define TEST_WINDOW_TEXT_EDGES		100			//Pixels of them that are text's smooth edges, at least.
#define TEST_WINDOW_FIRST_EDGE		64			//HCP65VideoBoard.h's VIDEO_WINDOW_FIRST_EDGE.
#define TEST_WINDOW_TEXT_TYPED		40			//Pixels more for a character typed: a caret is under 30.
#define TEST_WINDOW_TEXT_WAIT_RUNS	10			//After the typed character is drawn, for the frame that has it.
#define TEST_WINDOW_DEBUG			TestKernalOutput("wintest.debug")	//TestKernalPutExe's,
#define TEST_WINDOW_MAP				TestKernalOutput("wintest.map")		//and its map.
#define TEST_WINDOW_PROFILE_PART	200			//A call tree node is written if it is this part of the run or more.
#define TEST_WINDOW_PROFILE_MOST	100			//Functions in the report.
#define TEST_WINDOW_FONT_FILE		TestKernalOutput("WindowInter14.font65")
#define TEST_WINDOW_THEME_FILE		TestKernalOutput("WindowJewelDark.theme")


//////////////////////////////////////////////////////////////////////////
//
// The colour the Video Board shows for palette 0's entry uiEntry, as a
// frame's pixel has it.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalWindowEntry(CHCP65VideoBoard* pcVideo, uint32 uiEntry)
{
	return 0xFF000000 | ((uint32)pcVideo->Read(HCP65_VIDEO_RED + uiEntry) << 16) | ((uint32)pcVideo->Read(HCP65_VIDEO_GREEN + uiEntry) << 8) |
		(uint32)pcVideo->Read(HCP65_VIDEO_BLUE + uiEntry);
}


//////////////////////////////////////////////////////////////////////////
//
// The pixel at (x, y) of the 320 by 240 picture in a 640 by 480 frame.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalWindowPixel(uint32* puiFrame, int x, int y)
{
	return puiFrame[(2 * y) * 640 + 2 * x];
}


//////////////////////////////////////////////////////////////////////////
//
// szVariable (TEST_HCP65_WINDOW_FRAME, and TEST_HCP65_WINDOW_TEXT_FRAME
// for the label and the text field) names a file the window's 640 by 480
// frame is written to, four bytes a pixel (blue, green, red, 255), to look
// at.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalWindowWriteFrame(uint32* puiFrame, const char* szVariable)
{
	const char*	szFile;
	FILE*		pFile;

	szFile = getenv(szVariable);
	if (szFile && (szFile[0] != '\0'))
	{
		pFile = fopen(szFile, "wb");
		if (pFile)
		{
			fwrite(puiFrame, sizeof(uint32), 640 * 480, pFile);
			fclose(pFile);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Copies the blank SD card image to Output/WindowCard.img and puts
// wintest.exe, the drivers of its machine's boards, the console's font
// (for its text on the Video Board) and the math tables on it (the
// program is linked with them: without them every multiply is wrong).  With bText also what WindowLib's components read, both made here
// as the files WinHCP65Lib reads: TestWindowLib's font
// (TestWinHCP65WriteFontFile) and the Jewel dark theme's images
// (TestWinHCP65WriteThemeFile).
// The keyboard and the mouse are described in WinHCP65Lib, so no XML.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalPutWindowFiles(bool bText)
{
	static const char*	aszLibraries[] = { "StandardLib", "SupportLib", "InputLib", "WindowLib", "WinHCP65Lib", NULL };
	CFatImage			cImage;
	bool				bResult;

	if (!TestKernalCopyBlankCard(TEST_HCP65_WINDOW_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_WINDOW_PATH, TEST_HCP65_WINDOW_PROGRAM, aszLibraries, TEST_HCP65_WINDOW_HEAP, true) ||
		!TestKernalPutDriver(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_GRAPHICS_DRIVER_PATH, TEST_HCP65_GRAPHICS_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_PS2_DRIVER_PATH, TEST_HCP65_PS2_DRIVER) ||
		!TestKernalPutDriver(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER) ||
		!FatPutDiskFileOnImage(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_FONT_PATH, TEST_HCP65_FONT) ||
		!TestKernalPutTables(TEST_HCP65_WINDOW_CARD_IMAGE))
	{
		return false;
	}
	if (!bText)
	{
		return true;
	}

	cImage.Init();
	bResult = cImage.Open(TEST_HCP65_WINDOW_CARD_IMAGE);
	bResult = bResult && TestWinHCP65WriteFontFile(TEST_WINDOW_FONT_FILE);
	bResult = bResult && cImage.PutDiskFile("\\Input\\Inter14.font65", TEST_WINDOW_FONT_FILE);
	bResult = bResult && TestWinHCP65WriteThemeFile(TEST_WINDOW_THEME_FILE);
	bResult = bResult && cImage.PutDiskFile("\\Input\\JewelDark.theme", TEST_WINDOW_THEME_FILE);
	bResult = bResult && cImage.Save(TEST_HCP65_WINDOW_CARD_IMAGE);
	cImage.Close();
	cImage.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// WindowLib on the HCP65 (DRGViewPlan.txt Part D): wintest.exe (Programs/
// WindowTest) shows a WindowLib window through WinHCP65Lib on the Window
// machine, whose PS2 Board has the test's keyboard and mouse.  The picture
// is the window's: the theme's colours as the window palette's entries,
// another colour as the entry nearest it, the pointer in the middle.  The test
// moves the mouse; the pointer follows, what it covered is drawn again,
// and the program, which waits for the pointer to pass its line, exits.
// uiArgument is the program's: TEST_WINDOW_LEND for the console lending
// the keyboard with the screen, which the program's exit code tells.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalWindowBoxes(STestKernal* psKernal, uint16 uiArgument)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65PS2Board*			pcPS2;
	CHCP65VideoBoard*		pcVideo;
	CHCP65GraphicsBoard*	pcGraphics;
	CHCP65PS2Keyboard		cKeyboard;
	CHCP65PS2Mouse			cMouse;
	STestKernalStatus		sStatus;
	uint8*					puiRAM;
	uint32*					puiFrame;
	uint32					uiStatus;
	uint32					uiWidth;
	uint32					uiHeight;
	uint32					uiPanel;
	uint32					uiAccent;
	uint32					uiBright;
	uint32					uiEdge;
	uint64					uiShownCycles;
	int						iStep;
	int						i;

	if (!TestKernalPutWindowFiles(false))
	{
		AssertTrue(false);
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_WINDOW_PATH, uiArgument, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_WINDOW_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_SD, HCP65_SD_NAME);
	pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_VIDEO, HCP65_VIDEO_BOARD_NAME);
	pcGraphics = (CHCP65GraphicsBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_GRAPHICS, HCP65_GRAPHICS_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_PS2, HCP65_PS2_BOARD_NAME);
	cKeyboard.Init();
	cKeyboard.Attach(pcPS2->GetPort(0));
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	TestKernalStart(&cHCP65, psKernal);

	puiFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	iStep = 0;
	uiShownCycles = 0;
	uiPanel = 0;
	uiAccent = 0;
	uiBright = 0;
	uiEdge = 0;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_WINDOW_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_WINDOW_RUN_CYCLES);

		uiWidth = 0;
		uiHeight = 0;
		if ((iStep < 2) && pcVideo->GetFrame(puiFrame, 640, 480, &uiWidth, &uiHeight) && (uiWidth == 640) && (uiHeight == 480))
		{
			uiPanel = TestKernalWindowEntry(pcVideo, TEST_WINDOW_PANEL);
			uiAccent = TestKernalWindowEntry(pcVideo, TEST_WINDOW_ACCENT);
			uiBright = TestKernalWindowEntry(pcVideo, TEST_WINDOW_BRIGHT_TEXT);
			uiEdge = TestKernalWindowEntry(pcVideo, TEST_WINDOW_EDITOR);
			if ((iStep == 0) && cMouse.IsEnabled() && (TestKernalWindowPixel(puiFrame, 5, 5) == uiPanel) && (TestKernalWindowPixel(puiFrame, 161, 123) == uiBright))
			{
				//The window: its panel, the accent box (20, 20 to 119, 79), the orange box (200, 30 to 259, 59), which
				//is the window palette's entry nearest 255, 128, 0 (a canvas is entries only), and the outline (20, 150 to 299, 219).
				uiShownCycles = cHCP65.NumCycles();
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 319, 239));
				AssertInt((int)uiAccent, (int)TestKernalWindowPixel(puiFrame, 20, 20));
				AssertInt((int)uiAccent, (int)TestKernalWindowPixel(puiFrame, 119, 79));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 120, 80));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 19, 19));
				AssertInt((int)TestKernalWindowEntry(pcVideo, TEST_WINDOW_WARNING), (int)TestKernalWindowPixel(puiFrame, 230, 45));
				AssertInt((int)TestKernalWindowEntry(pcVideo, TEST_WINDOW_WARNING), (int)TestKernalWindowPixel(puiFrame, 259, 59));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 260, 60));
				AssertInt((int)uiBright, (int)TestKernalWindowPixel(puiFrame, 20, 150));
				AssertInt((int)uiBright, (int)TestKernalWindowPixel(puiFrame, 299, 219));
				AssertInt((int)uiBright, (int)TestKernalWindowPixel(puiFrame, 150, 150));
				AssertInt((int)uiBright, (int)TestKernalWindowPixel(puiFrame, 20, 200));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 21, 151));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 298, 218));

				//The pointer, an arrow with its tip in the middle of the screen: its edge, its inside, and the window
				//beside it.
				AssertInt((int)uiEdge, (int)TestKernalWindowPixel(puiFrame, 160, 120));
				AssertInt((int)uiBright, (int)TestKernalWindowPixel(puiFrame, 161, 122));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 162, 120));

				TestKernalWindowWriteFrame(puiFrame, "TEST_HCP65_WINDOW_FRAME");

				//The pointer goes 70 right and 60 down, to inside the outline.  The window draws nothing for it.
				cMouse.Move(70, 60);
				iStep = 1;
			}
			else if ((iStep == 1) && (TestKernalWindowPixel(puiFrame, 231, 183) == uiBright))
			{
				//The pointer is at (230, 180), and where it was is the panel again.
				AssertInt((int)uiEdge, (int)TestKernalWindowPixel(puiFrame, 230, 180));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 160, 120));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 161, 122));

				//Past the program's line: it ends.
				cMouse.Move(60, 0);
				iStep = 2;
			}
		}

		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("window run %d: state %d, exit %d, step %d, frame %ux%u, pixel %08X\n", i, sStatus.uiState, sStatus.uiExitCode, iStep, uiWidth, uiHeight,
				(uiWidth == 640) ? TestKernalWindowPixel(puiFrame, 5, 5) : 0);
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
	AssertInt(2, iStep);

	//The boxes and the picture were the Graphics Board's work.
	AssertTrue(pcGraphics->NumBytesCopied() > 100000);
	if (getenv("TEST_HCP65_TIMES"))
	{
		printf("Window: shown after %llu cycles, ended after %llu; the Graphics Board copied %llu bytes\n", (unsigned long long)uiShownCycles,
			(unsigned long long)cHCP65.NumCycles(), (unsigned long long)pcGraphics->NumBytesCopied());
	}

	free(puiFrame);
	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// wintest.exe with a view (WinHCP65View.h): the view shows the program's
// frame, the pointer is drawn over it, and the frame is shown again when
// the program changes it.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalWindowView(STestKernal* psKernal)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65PS2Board*			pcPS2;
	CHCP65VideoBoard*		pcVideo;
	CHCP65GraphicsBoard*	pcGraphics;
	CHCP65PS2Keyboard		cKeyboard;
	CHCP65PS2Mouse			cMouse;
	STestKernalStatus		sStatus;
	uint8*					puiRAM;
	uint32*					puiFrame;
	uint32					uiStatus;
	uint32					uiWidth;
	uint32					uiHeight;
	uint32					uiPanel;
	uint32					uiAccent;
	uint32					uiBright;
	uint32					uiEdge;
	uint32					uiPixel;
	uint32					uiInside;
	uint32					uiAround;
	int						iLeft;
	int						iTop;
	int						iRight;
	int						iBottom;
	int						x;
	int						y;
	int						iStep;
	int						i;

	if (!TestKernalPutWindowFiles(false))
	{
		AssertTrue(false);
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_WINDOW_PATH, TEST_WINDOW_VIEW, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_WINDOW_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_SD, HCP65_SD_NAME);
	pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_VIDEO, HCP65_VIDEO_BOARD_NAME);
	pcGraphics = (CHCP65GraphicsBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_GRAPHICS, HCP65_GRAPHICS_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_PS2, HCP65_PS2_BOARD_NAME);
	cKeyboard.Init();
	cKeyboard.Attach(pcPS2->GetPort(0));
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	TestKernalStart(&cHCP65, psKernal);

	puiFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	iStep = 0;
	iLeft = 0;
	iTop = 0;
	iRight = 0;
	iBottom = 0;
	uiPanel = 0;
	uiAccent = 0;
	uiBright = 0;
	uiEdge = 0;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_WINDOW_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_WINDOW_RUN_CYCLES);
		uiWidth = 0;
		uiHeight = 0;
		if ((iStep < 3) && pcVideo->GetFrame(puiFrame, 640, 480, &uiWidth, &uiHeight) && (uiWidth == 640) && (uiHeight == 480))
		{
			uiPanel = TestKernalWindowEntry(pcVideo, TEST_WINDOW_PANEL);
			uiAccent = TestKernalWindowEntry(pcVideo, TEST_WINDOW_ACCENT);
			uiBright = TestKernalWindowEntry(pcVideo, TEST_WINDOW_BRIGHT_TEXT);
			uiEdge = TestKernalWindowEntry(pcVideo, TEST_WINDOW_EDITOR);
			if ((iStep == 0) && cMouse.IsEnabled() && (TestKernalWindowPixel(puiFrame, 319, 239) == uiPanel) && (TestKernalWindowPixel(puiFrame, 161, 123) == uiBright))
			{
				//The frame where the view is, all of it and no more, and the window around it.
				uiAround = 0;
				uiInside = 0;
				for (y = 0; y < TEST_WINDOW_HEIGHT; y++)
				{
					for (x = 0; x < TEST_WINDOW_WIDTH; x++)
					{
						uiPixel = TestKernalWindowPixel(puiFrame, x, y);
						if (uiPixel == uiAccent)
						{
							if (uiInside == 0)
							{
								iLeft = x;
								iTop = y;
							}
							uiInside++;
							iRight = x;
							iBottom = y;
						}
						else if (uiPixel == uiPanel)
						{
							uiAround++;
						}
					}
				}
				AssertInt(TEST_WINDOW_VIEW_WIDTH * TEST_WINDOW_VIEW_HEIGHT, (int)uiInside);
				AssertInt(TEST_WINDOW_VIEW_WIDTH - 1, iRight - iLeft);
				AssertInt(TEST_WINDOW_VIEW_HEIGHT - 1, iBottom - iTop);
				AssertTrue(uiAround > (uint32)(TEST_WINDOW_WIDTH * TEST_WINDOW_HEIGHT - TEST_WINDOW_VIEW_WIDTH * TEST_WINDOW_VIEW_HEIGHT - 400));  //But the pointer.
				AssertTrue((iRight < 160) && (iBottom < 120));
				TestKernalWindowWriteFrame(puiFrame, "TEST_HCP65_WINDOW_VIEW_FRAME");

				//The pointer goes onto the view: it is drawn over the frame, and the window is back where it was.
				cMouse.Move(iLeft + 40 - 160, iTop + 40 - 120);
				iStep = 1;
			}
			else if ((iStep == 1) && (TestKernalWindowPixel(puiFrame, iLeft + 41, iTop + 43) == uiBright))
			{
				AssertInt((int)uiEdge, (int)TestKernalWindowPixel(puiFrame, iLeft + 40, iTop + 40));
				AssertInt((int)uiAccent, (int)TestKernalWindowPixel(puiFrame, iLeft + 42, iTop + 40));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 160, 120));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 161, 122));
				//Past the line at which the program changes the frame.
				cMouse.Move(TEST_WINDOW_VIEW_CHANGE_X + 10 - (iLeft + 40), 0);
				iStep = 2;
			}
			else if ((iStep == 2) && (TestKernalWindowPixel(puiFrame, iLeft, iTop) == TestKernalWindowEntry(pcVideo, TEST_WINDOW_WARNING)))
			{
				//The frame is the other colour, all of it, where the pointer was too; the window wasn't drawn again.
				uiInside = 0;
				for (y = iTop; y <= iBottom; y++)
				{
					for (x = iLeft; x <= iRight; x++)
					{
						if (TestKernalWindowPixel(puiFrame, x, y) == TestKernalWindowEntry(pcVideo, TEST_WINDOW_WARNING))
						{
							uiInside++;
						}
					}
				}
				AssertInt(TEST_WINDOW_VIEW_WIDTH * TEST_WINDOW_VIEW_HEIGHT, (int)uiInside);
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, iRight + 1, iTop));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, iLeft, iBottom + 1));
				//Past the program's line: it ends.
				cMouse.Move(50, 0);
				iStep = 3;
			}
		}
		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("window run %d: state %d, exit %d, step %d, frame %ux%u, pixel %08X\n", i, sStatus.uiState, sStatus.uiExitCode, iStep, uiWidth, uiHeight,
				(uiWidth == 640) ? TestKernalWindowPixel(puiFrame, 5, 5) : 0);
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
	AssertInt(3, iStep);
	free(puiFrame);
	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// wintest.exe run with uiArgument on the card made already, at most
// iRuns runs: it checks what it is given and exits with 0.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalWindowExits(STestKernal* psKernal, uint16 uiArgument, int iRuns)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	STestKernalStatus	sStatus;
	uint8*				puiRAM;
	uint32				uiStatus;
	int					i;

	TestKernalSetStartUp(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_WINDOW_PATH, uiArgument, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_WINDOW_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_SD, HCP65_SD_NAME);
	TestKernalStart(&cHCP65, psKernal);

	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < iRuns; i++)
	{
		cHCP65.Run(TEST_WINDOW_RUN_CYCLES);
		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}

	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The console takes the keyboard again (DRGViewPlan D-9): wintest.exe
// gives the screen back holding the keyboard, so the console's input is
// the UART Board's; once the program lets the keyboard go, the console's
// next read has it, and the UART's port is free.  The program checks it.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalWindowGuard(STestKernal* psKernal)
{
	if (!TestKernalPutWindowFiles(false))
	{
		AssertTrue(false);
		return;
	}
	TestKernalWindowExits(psKernal, TEST_WINDOW_GUARD, TEST_WINDOW_GUARD_RUNS);
}


//////////////////////////////////////////////////////////////////////////
//
// Files hard to read, on the machine (HCP65CleanupPlan1 W1 and W2):
// wintest.exe reads a font of TEST_WIN_HCP65_MANY_GLYPHS glyphs whole,
// more than 64KB of them, and refuses the Jewel dark theme's file with
// TEST_WINDOW_LONG_BYTES more.  Each was allocated by a 16 bit size that
// wrapped, and then written past.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalWindowFiles(STestKernal* psKernal)
{
	CFatImage	cImage;
	bool		bResult;

	bResult = TestKernalPutWindowFiles(false);
	bResult = bResult && TestWinHCP65WriteManyGlyphsFont(TEST_WINDOW_MANY_FILE, TEST_WIN_HCP65_MANY_GLYPHS);
	bResult = bResult && TestWinHCP65WriteThemeFile(TEST_WINDOW_LONG_FILE);
	bResult = bResult && TestWinHCP65AddZeros(TEST_WINDOW_LONG_FILE, TEST_WINDOW_LONG_BYTES);
	cImage.Init();
	bResult = bResult && cImage.Open(TEST_HCP65_WINDOW_CARD_IMAGE);
	bResult = bResult && cImage.PutDiskFile("\\Input\\Many.font65", TEST_WINDOW_MANY_FILE);
	bResult = bResult && cImage.PutDiskFile("\\Input\\Long.theme", TEST_WINDOW_LONG_FILE);
	bResult = bResult && cImage.Save(TEST_HCP65_WINDOW_CARD_IMAGE);
	cImage.Close();
	cImage.Kill();
	AssertTrue(bResult);
	if (bResult)
	{
		TestKernalWindowExits(psKernal, TEST_WINDOW_FILES, TEST_WINDOW_FILES_RUNS);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The sum of the pixels of the picture's top TEST_WINDOW_TEXT_ROWS rows,
// where the label and the text field are, and how many of them aren't
// uiPanel.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalWindowTextSum(uint32* puiFrame, uint32 uiPanel, uint32* puiDrawn)
{
	uint32	uiSum;
	uint32	uiPixel;
	int		x;
	int		y;

	uiSum = 0;
	*puiDrawn = 0;
	for (y = 0; y < TEST_WINDOW_TEXT_ROWS; y++)
	{
		for (x = 0; x < TEST_WINDOW_WIDTH; x++)
		{
			uiPixel = TestKernalWindowPixel(puiFrame, x, y);
			uiSum = uiSum * 31 + uiPixel;
			if (uiPixel != uiPanel)
			{
				(*puiDrawn)++;
			}
		}
	}
	return uiSum;
}


//////////////////////////////////////////////////////////////////////////
//
// How many pixels of the picture's top TEST_WINDOW_TEXT_ROWS rows are an
// edge of text: one of the window palette's entries between a text colour
// and its background (VIDEO_WINDOW_FIRST_EDGE on), which only smooth text
// is drawn in.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalWindowTextEdges(CHCP65VideoBoard* pcVideo, uint32* puiFrame)
{
	uint32	auiEdges[256 - TEST_WINDOW_FIRST_EDGE];
	uint32	uiEdges;
	uint32	uiPixel;
	int		i;
	int		x;
	int		y;

	for (i = TEST_WINDOW_FIRST_EDGE; i < 256; i++)
	{
		auiEdges[i - TEST_WINDOW_FIRST_EDGE] = TestKernalWindowEntry(pcVideo, (uint32)i);
	}

	uiEdges = 0;
	for (y = 0; y < TEST_WINDOW_TEXT_ROWS; y++)
	{
		for (x = 0; x < TEST_WINDOW_WIDTH; x++)
		{
			uiPixel = TestKernalWindowPixel(puiFrame, x, y);
			for (i = 0; i < 256 - TEST_WINDOW_FIRST_EDGE; i++)
			{
				if (auiEdges[i] == uiPixel)
				{
					uiEdges++;
					break;
				}
			}
		}
	}
	return uiEdges;
}


//////////////////////////////////////////////////////////////////////////
//
// Ticks the server and polls the client until it has stopped for
// something other than a process started or a driver loaded.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalWindowDebugWait(CDebugServer* pcServer, CDebugClient* pcClient)
{
	size	uiStops;
	int		i;

	uiStops = pcClient->NumStops() + 1;
	for (i = 0; i < TEST_WINDOW_MAX_RUNS; i++)
	{
		pcServer->Tick(TEST_WINDOW_RUN_CYCLES);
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
// WindowLib's components on the HCP65: wintest.exe with TEST_WINDOW_TEXT
// reads the card's font, describes its keyboard and mouse and shows a label
// and a text field, which has the focus.  The test sees them drawn (the
// label's and the field's pixels on the panel), types A on the PS/2
// keyboard, sees the character drawn, and moves the mouse past the
// program's line.  The program exits with 0 only if the field then holds
// what it began with and an a: the key went from the keyboard's scan code
// through InputLib and WindowLib's key map to the focused component.
//
// With szProfile (TEST_HCP65_WINDOW_PROFILE names the file) the program is
// profiled from its start to its end, through the debugger as
// TestHCP65KernalProfile's is: the report of its functions is written to
// the file and its call tree to the file with ".tree" after it.  It runs
// many times slower.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalWindowText(STestKernal* psKernal, const char* szProfile)
{
	CHCP65DebugTarget		cTarget;
	CSharedMemoryChannel	cServerChannel;
	CSharedMemoryChannel	cClientChannel;
	CDebugServer			cServer;
	CDebugClient			cClient;
	CAsmDebugInfo			cDebug;
	CTextFile				cMap;
	CAsmProfile				cProfile;
	CAsm65ProfileRecorder	cRecorder;
	CAsmProfileCounts		cCounts;
	CChars					szTree;
	FILE*					pFile;
	uint32					uiUser;
	uint32					uiProcess;
	bool					bProfiled;
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65PS2Board*			pcPS2;
	CHCP65VideoBoard*		pcVideo;
	CHCP65PS2Keyboard		cKeyboard;
	CHCP65PS2Mouse			cMouse;
	STestKernalStatus		sStatus;
	uint8*					puiRAM;
	uint32*					puiFrame;
	uint32					uiStatus;
	uint32					uiWidth;
	uint32					uiHeight;
	uint32					uiPanel;
	uint32					uiBright;
	uint32					uiSum;
	uint32					uiShownSum;
	uint32					uiDrawn;
	uint32					uiShownDrawn;
	uint64					uiShownCycles;
	uint64					uiTypedCycles;
	uint64					auiStageCycles[TEST_WINDOW_STAGES];
	int						iStep;
	int						iWait;
	int						i;

	if (!TestKernalPutWindowFiles(true))
	{
		AssertTrue(false);
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_WINDOW_PATH, TEST_WINDOW_TEXT, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_WINDOW_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_SD, HCP65_SD_NAME);
	pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_VIDEO, HCP65_VIDEO_BOARD_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_PS2, HCP65_PS2_BOARD_NAME);
	cKeyboard.Init();
	cKeyboard.Attach(pcPS2->GetPort(0));
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	TestKernalStart(&cHCP65, psKernal);

	bProfiled = false;
	uiUser = 0;
	uiProcess = DEBUG_PROCESS_ANY;
	if (szProfile)
	{
		cDebug.Init();
		AssertTrue(cDebug.ReadFile(TEST_WINDOW_DEBUG));
		cMap.Init();
		AssertTrue(cMap.Read(TEST_WINDOW_MAP));
		cProfile.Init();
		cRecorder.Init(&cProfile, cMap.Text(), cDebug.GetLines(), ASM65_PROFILE_REGISTERS_W65C816);
		cTarget.Init(&cHCP65);
		cServerChannel.Init();
		cClientChannel.Init();
		AssertTrue(cServerChannel.Create("TestHCP65KernalWindow"));
		AssertTrue(cClientChannel.Connect("TestHCP65KernalWindow"));
		cServer.Init(&cServerChannel, &cTarget);
		cClient.Init(&cClientChannel);
		AssertTrue(cClient.Hello());
		AssertTrue(TestKernalWindowDebugWait(&cServer, &cClient));
		AssertTrue(cClient.CanProfile());
		AssertTrue(cClient.FindBreakpointSpace("User", &uiUser));
		AssertTrue(cClient.Continue());
	}

	puiFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	iStep = 0;
	iWait = 0;
	uiShownCycles = 0;
	uiTypedCycles = 0;
	uiShownSum = 0;
	uiShownDrawn = 0;
	uiDrawn = 0;
	memset(auiStageCycles, 0, sizeof(auiStageCycles));
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_WINDOW_TEXT_MAX_RUNS; i++)
	{
		if (szProfile)
		{
			//Counted in the program's process, from its start.
			cServer.Tick(TEST_WINDOW_RUN_CYCLES);
			cClient.Poll(1);
			if (!bProfiled && cClient.IsStopped() && (cClient.GetStopReason() == DS_Process) && cClient.FindProcess(TEST_HCP65_WINDOW_PATH, &uiProcess))
			{
				AssertTrue(cClient.Profile(cRecorder.GetProgram(), uiUser, uiProcess));
				bProfiled = true;
			}
			if (cClient.IsStopped())
			{
				cClient.Continue();
			}
		}
		else
		{
			cHCP65.Run(TEST_WINDOW_RUN_CYCLES);
		}

		uiWidth = 0;
		uiHeight = 0;
		if ((iStep < 3) && pcVideo->GetFrame(puiFrame, 640, 480, &uiWidth, &uiHeight) && (uiWidth == 640) && (uiHeight == 480))
		{
			uiPanel = TestKernalWindowEntry(pcVideo, TEST_WINDOW_PANEL);
			uiBright = TestKernalWindowEntry(pcVideo, TEST_WINDOW_BRIGHT_TEXT);
			uiSum = TestKernalWindowTextSum(puiFrame, uiPanel, &uiDrawn);
			if ((iStep == 0) && cMouse.IsEnabled() && (TestKernalWindowPixel(puiFrame, 319, 239) == uiPanel) && (TestKernalWindowPixel(puiFrame, 161, 123) == uiBright) &&
				(uiDrawn > TEST_WINDOW_TEXT_DRAWN))
			{
				//The window, with the label's and the field's pixels on the panel, the text's edges smooth: the
				//label's canvas is transparent, so its edges took their colours when it was drawn on the panel.
				AssertTrue(TestKernalWindowTextEdges(pcVideo, puiFrame) > TEST_WINDOW_TEXT_EDGES);
				uiShownCycles = cHCP65.NumCycles();
				uiShownSum = uiSum;
				uiShownDrawn = uiDrawn;
				TestKernalWindowWriteFrame(puiFrame, "TEST_HCP65_WINDOW_TEXT_FRAME");
				AssertTrue(cKeyboard.Key("A", true));
				AssertTrue(cKeyboard.Key("A", false));
				iStep = 1;
			}
			else if ((iStep == 1) && (uiDrawn > uiShownDrawn + TEST_WINDOW_TEXT_TYPED))
			{
				//More of the field is drawn: the character (a caret alone is fewer pixels).
				uiTypedCycles = cHCP65.NumCycles();
				iStep = 2;
			}
			else if (iStep == 2)
			{
				iWait++;
				if (iWait == TEST_WINDOW_TEXT_WAIT_RUNS)
				{
					TestKernalWindowWriteFrame(puiFrame, "TEST_HCP65_WINDOW_TYPED_FRAME");
					cMouse.Move(100, 0);
					iStep = 3;
				}
			}
		}

		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if ((sStatus.uiUserValue > 0) && (sStatus.uiUserValue < TEST_WINDOW_STAGES) && (auiStageCycles[sStatus.uiUserValue] == 0))
		{
			auiStageCycles[sStatus.uiUserValue] = cHCP65.NumCycles();
		}
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("window text run %d: state %d, exit %d, step %d, frame %ux%u, drawn %u\n", i, sStatus.uiState, sStatus.uiExitCode, iStep, uiWidth, uiHeight, uiDrawn);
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
	AssertInt(3, iStep);
	if (getenv("TEST_HCP65_TIMES"))
	{
		//To the nearest run, TEST_WINDOW_RUN_CYCLES.
		printf("Window text, cycles: to main %llu, the font %llu, the theme %llu, the components %llu, the keyboard and mouse %llu, their chords %llu, "
			"shown %llu, the typed character %llu\n", (unsigned long long)auiStageCycles[1], (unsigned long long)(auiStageCycles[2] - auiStageCycles[1]),
			(unsigned long long)(auiStageCycles[3] - auiStageCycles[2]), (unsigned long long)(auiStageCycles[4] - auiStageCycles[3]),
			(unsigned long long)(auiStageCycles[5] - auiStageCycles[4]), (unsigned long long)(auiStageCycles[6] - auiStageCycles[5]),
			(unsigned long long)(uiShownCycles - auiStageCycles[6]), (unsigned long long)(uiTypedCycles - uiShownCycles));
	}

	if (szProfile)
	{
		//Its counts came when it ended.
		for (i = 0; (i < 100) && (cClient.NumProfileCounts() == 0); i++)
		{
			cServer.Tick(0);
			cClient.Poll(1);
		}
		AssertTrue(bProfiled);
		AssertInt(1, (int)cClient.NumProfileCounts());
		cCounts.Init();
		AssertTrue(cClient.GetProfileCounts(&cCounts));
		AssertTrue(cRecorder.AddCounts(&cCounts));
		cCounts.Kill();
		AssertTrue(cProfile.WriteReport(szProfile, TEST_WINDOW_PROFILE_MOST));
		szTree.Init(szProfile)->Append(".tree");
		pFile = fopen(szTree.Text(), "w");
		if (pFile)
		{
			fprintf(pFile, "%llu cycles\n", (unsigned long long)cProfile.NumCycles());
			TestKernalWriteProfileTree(pFile, &cProfile, ASM_TREE_ROOT, -1, cProfile.NumCycles() / TEST_WINDOW_PROFILE_PART);
			fclose(pFile);
		}
		szTree.Kill();
		cClient.Kill();
		cServer.Kill();
		cClientChannel.Kill();
		cServerChannel.Kill();
		cTarget.Kill();
		cRecorder.Kill();
		cProfile.Kill();
		cMap.Kill();
		cDebug.Kill();
	}

	free(puiFrame);
	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalWindow(STestKernal* psKernal)
{
	const char*	szProfile;

	szProfile = getenv("TEST_HCP65_WINDOW_PROFILE");
	if (szProfile && (szProfile[0] != '\0'))
	{
		TestKernalWindowText(psKernal, szProfile);
		return;
	}
	TestKernalWindowBoxes(psKernal, 0);
	TestKernalWindowBoxes(psKernal, TEST_WINDOW_LEND);
	TestKernalWindowView(psKernal);
	TestKernalWindowGuard(psKernal);
	TestKernalWindowFiles(psKernal);
	TestKernalWindowText(psKernal, NULL);
}


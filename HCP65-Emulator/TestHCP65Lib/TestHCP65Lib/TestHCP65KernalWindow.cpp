#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65PS2Keyboard.h"
#include "HCP65Lib/HCP65PS2Mouse.h"
#include "HCP65Lib/HCP65Video.h"
#include "HCP65Lib/HCP65Graphics.h"
#include "BaseLib/FatImageFile.h"
#include "SupportLib/ColourARGB32.h"
#include "WindowLib/JewelTheme.h"
#include "User/HCP65VideoBoard.h"
#include "TestHCP65KernalProfiler.h"
#include "TestLib/Assert.h"
#include "HCP65ExeBuilder.h"
#include "Programs/WindowTest/WindowTest.h"
#include "TestHCP65Kernal.h"
#include "TestWinHCP65.h"


static_assert(TEST_WIN_HCP65_MANY_GLYPHS == WINDOW_TEST_MANY_GLYPHS, "wintest.exe reads the many glyphs' font TestWinHCP65 writes.");


#define TEST_WINDOW_WIDTH			320
#define TEST_WINDOW_HEIGHT			240
#define TEST_WINDOW_RUN_CYCLES		2000000
#define TEST_WINDOW_MAX_RUNS		4000
#define TEST_WINDOW_GUARD_RUNS		200
#define TEST_WINDOW_FILES_RUNS		2000		//WINDOW_TEST_FILES's run, which reads TEST_WIN_HCP65_MANY_GLYPHS glyphs.
#define TEST_WINDOW_MANY_FILE		TestKernalOutput("WindowMany.font65")
#define TEST_WINDOW_LONG_FILE		TestKernalOutput("WindowLong.theme")
#define TEST_WINDOW_TEXT_MAX_RUNS	8000		//The font is read and the theme and the devices made first.
#define TEST_WINDOW_TEXT_ROWS		100
#define TEST_WINDOW_TEXT_DRAWN		200			//Pixels of a label and a field, at least.
#define TEST_WINDOW_TEXT_EDGES		100			//Pixels of them that are text's smooth edges, at least.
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
// The window palette's theme colours (the Video Board driver's copy,
// loaded in palette 0) are the Jewel dark theme's: each EThemeColour's
// entry against CJewelTheme::GetDarkColour.
//
//////////////////////////////////////////////////////////////////////////
static void AssertKernalWindowJewel(CHCP65VideoBoard* pcVideo)
{
	int		i;
	uint32	uiRed;
	uint32	uiGreen;
	uint32	uiBlue;
	uint32	uiAlpha;

	for (i = 0; i < TC_NumColours; i++)
	{
		Get32BitColour(&uiRed, &uiGreen, &uiBlue, &uiAlpha, CJewelTheme::GetDarkColour((EThemeColour)i));
		AssertInt((int)(0xFF000000 | (uiRed << 16) | (uiGreen << 8) | uiBlue), (int)TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(i)));
	}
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
// The Window machine's drivers all loaded, where the debug port was told:
// each in one bank of MPU RAM between the kernal and its heap, none over
// another.  The Video Board's, most of a bank, starts one, and leaves a gap
// at the end of the bank before: the Graphics Board's, loaded after it, is
// in the gap, and the PS2 Board's too if the rest of it is enough
// (Kernal/KernalDriverLoader.cpp's KernalDriverMemory).
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalWindowDrivers(STestKernal* psKernal, CHCP65* pcHCP65, STestKernalStatus* psStatus)
{
	CHCP65DebugPort*	pcPort;
	SHCP65DebugDriver*	psDriver;
	SHCP65DebugDriver*	psOther;
	SHCP65DebugDriver*	apsDrivers[TEST_HCP65_WINDOW_PS2 + 1];
	uint32				uiGap;
	bool				bFits;
	size				ui;
	size				uj;

	AssertInt((1 << TEST_HCP65_WINDOW_UART) | (1 << TEST_HCP65_WINDOW_VIDEO) | (1 << TEST_HCP65_WINDOW_GRAPHICS) | (1 << TEST_HCP65_WINDOW_PS2), psStatus->uiLoadedDrivers);
	pcPort = pcHCP65->GetDebugPort();
	memset(apsDrivers, 0, sizeof(apsDrivers));
	for (ui = 0; ui < pcPort->NumDrivers(); ui++)
	{
		psDriver = pcPort->GetDriver(ui);
		AssertTrue(psDriver->uiAddress >= psKernal->uiKernalEnd);
		AssertTrue(psDriver->uiAddress + psDriver->uiSize <= 0x060000);
		AssertInt(psDriver->uiAddress >> 16, (psDriver->uiAddress + psDriver->uiSize - 1) >> 16);
		for (uj = 0; uj < ui; uj++)
		{
			psOther = pcPort->GetDriver(uj);
			AssertTrue((psDriver->uiAddress >= psOther->uiAddress + psOther->uiSize) || (psOther->uiAddress >= psDriver->uiAddress + psDriver->uiSize));
		}
		if (psDriver->uiSlot <= TEST_HCP65_WINDOW_PS2)
		{
			apsDrivers[psDriver->uiSlot] = psDriver;
		}
	}
	AssertNotNull(apsDrivers[TEST_HCP65_WINDOW_VIDEO]);
	AssertNotNull(apsDrivers[TEST_HCP65_WINDOW_GRAPHICS]);
	AssertNotNull(apsDrivers[TEST_HCP65_WINDOW_PS2]);
	if (!apsDrivers[TEST_HCP65_WINDOW_VIDEO] || !apsDrivers[TEST_HCP65_WINDOW_GRAPHICS] || !apsDrivers[TEST_HCP65_WINDOW_PS2])
	{
		return;
	}
	AssertTrue(apsDrivers[TEST_HCP65_WINDOW_GRAPHICS]->uiAddress < apsDrivers[TEST_HCP65_WINDOW_VIDEO]->uiAddress);
	uiGap = (apsDrivers[TEST_HCP65_WINDOW_GRAPHICS]->uiAddress + apsDrivers[TEST_HCP65_WINDOW_GRAPHICS]->uiSize + 3) & ~(uint32)3;
	bFits = uiGap + apsDrivers[TEST_HCP65_WINDOW_PS2]->uiSize <= apsDrivers[TEST_HCP65_WINDOW_VIDEO]->uiAddress;
	AssertBool(bFits, apsDrivers[TEST_HCP65_WINDOW_PS2]->uiAddress < apsDrivers[TEST_HCP65_WINDOW_VIDEO]->uiAddress);
}


//////////////////////////////////////////////////////////////////////////
//
// WindowLib on the HCP65: wintest.exe (Programs/WindowTest) shows a
// WindowLib window through WinHCP65Lib on the Window machine, whose PS2
// Board has the test's keyboard and mouse.  The picture is the window's:
// the theme's colours as the window palette's entries, another colour as
// the entry nearest it, the pointer in the middle.  The test moves the
// mouse; the pointer follows, what it covered is drawn again, and the
// program, which waits for the pointer to pass its line, exits.  uiArgument
// is the program's: WINDOW_TEST_LEND for the console lending the keyboard
// with the screen, which the program's exit code tells.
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
			uiPanel = TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Panel));
			uiAccent = TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Accent));
			uiBright = TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_BrightText));
			uiEdge = TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Editor));
			if ((iStep == 0) && cMouse.IsEnabled() && (uiPanel != uiBright) && (TestKernalWindowPixel(puiFrame, 5, 5) == uiPanel) && (TestKernalWindowPixel(puiFrame, 161, 123) == uiBright))
			{
				//The window: its panel, the accent box (20, 20 to 119, 79), the orange box (200, 30 to 259, 59), which
				//is the window palette's entry nearest 255, 128, 0 (a canvas is entries only), and the outline (20, 150 to 299, 219).
				//The palette's theme colours are all the Jewel dark theme's.
				uiShownCycles = cHCP65.NumCycles();
				AssertKernalWindowJewel(pcVideo);
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 319, 239));
				AssertInt((int)uiAccent, (int)TestKernalWindowPixel(puiFrame, 20, 20));
				AssertInt((int)uiAccent, (int)TestKernalWindowPixel(puiFrame, 119, 79));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 120, 80));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, 19, 19));
				AssertInt((int)TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Warning)), (int)TestKernalWindowPixel(puiFrame, 230, 45));
				AssertInt((int)TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Warning)), (int)TestKernalWindowPixel(puiFrame, 259, 59));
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
	TestKernalWindowDrivers(psKernal, &cHCP65, &sStatus);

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
// the program changes it: all of it, then only the part it says.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalWindowView(STestKernal* psKernal)
{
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
	TestKernalSetStartUp(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_WINDOW_PATH, WINDOW_TEST_VIEW, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_WINDOW_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_SD, HCP65_SD_NAME);
	pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_VIDEO, HCP65_VIDEO_BOARD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_WINDOW_GRAPHICS, HCP65_GRAPHICS_NAME);	//Checked, though this test doesn't use it.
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
		if ((iStep < 4) && pcVideo->GetFrame(puiFrame, 640, 480, &uiWidth, &uiHeight) && (uiWidth == 640) && (uiHeight == 480))
		{
			uiPanel = TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Panel));
			uiAccent = TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Accent));
			uiBright = TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_BrightText));
			uiEdge = TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Editor));
			if ((iStep == 0) && cMouse.IsEnabled() && (uiPanel != uiBright) && (TestKernalWindowPixel(puiFrame, 319, 239) == uiPanel) && (TestKernalWindowPixel(puiFrame, 161, 123) == uiBright))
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
				AssertInt(WINDOW_TEST_VIEW_WIDTH * WINDOW_TEST_VIEW_HEIGHT, (int)uiInside);
				AssertInt(WINDOW_TEST_VIEW_WIDTH - 1, iRight - iLeft);
				AssertInt(WINDOW_TEST_VIEW_HEIGHT - 1, iBottom - iTop);
				AssertTrue(uiAround > (uint32)(TEST_WINDOW_WIDTH * TEST_WINDOW_HEIGHT - WINDOW_TEST_VIEW_WIDTH * WINDOW_TEST_VIEW_HEIGHT - 400));  //But the pointer.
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
				cMouse.Move(WINDOW_TEST_CHANGE_X + 10 - (iLeft + 40), 0);
				iStep = 2;
			}
			else if ((iStep == 2) && (TestKernalWindowPixel(puiFrame, iLeft, iTop) == TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Warning))))
			{
				//The frame is the other colour, all of it, where the pointer was too; the window wasn't drawn again.
				uiInside = 0;
				for (y = iTop; y <= iBottom; y++)
				{
					for (x = iLeft; x <= iRight; x++)
					{
						if (TestKernalWindowPixel(puiFrame, x, y) == TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Warning)))
						{
							uiInside++;
						}
					}
				}
				AssertInt(WINDOW_TEST_VIEW_WIDTH * WINDOW_TEST_VIEW_HEIGHT, (int)uiInside);
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, iRight + 1, iTop));
				AssertInt((int)uiPanel, (int)TestKernalWindowPixel(puiFrame, iLeft, iBottom + 1));
				//Past the line at which the program changes the frame again, but shows a part of it.
				cMouse.Move(20, 0);
				iStep = 3;
			}
			else if ((iStep == 3) && (TestKernalWindowPixel(puiFrame, iLeft + WINDOW_TEST_PART_LEFT, iTop + WINDOW_TEST_PART_TOP) == uiAccent))
			{
				//What is drawn is the rectangle round the part and the pointer, to its right: above and left of it, and
				//below, the view is as it was.
				AssertInt((int)uiAccent, (int)TestKernalWindowPixel(puiFrame, iLeft + WINDOW_TEST_PART_RIGHT - 1, iTop + WINDOW_TEST_PART_BOTTOM - 1));
				for (x = iLeft; x <= iRight; x++)
				{
					AssertInt((int)TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Warning)), (int)TestKernalWindowPixel(puiFrame, x, iTop + WINDOW_TEST_PART_TOP - 1));
					AssertInt((int)TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Warning)), (int)TestKernalWindowPixel(puiFrame, x, iBottom));
				}
				for (y = iTop; y <= iBottom; y++)
				{
					AssertInt((int)TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Warning)), (int)TestKernalWindowPixel(puiFrame, iLeft + WINDOW_TEST_PART_LEFT - 1, y));
				}
				//Past the program's line: it ends.
				cMouse.Move(50, 0);
				iStep = 4;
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
	AssertInt(4, iStep);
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
// The console takes the keyboard again: wintest.exe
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
	TestKernalWindowExits(psKernal, WINDOW_TEST_GUARD, TEST_WINDOW_GUARD_RUNS);
}


//////////////////////////////////////////////////////////////////////////
//
// Files hard to read, on the machine:
// wintest.exe reads a font of TEST_WIN_HCP65_MANY_GLYPHS glyphs whole,
// more than 64KB of them, and refuses the Jewel dark theme's file with
// WINDOW_TEST_LONG_BYTES more.  Each was allocated by a 16 bit size that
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
	bResult = bResult && TestWinHCP65AddZeros(TEST_WINDOW_LONG_FILE, WINDOW_TEST_LONG_BYTES);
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
		TestKernalWindowExits(psKernal, WINDOW_TEST_FILES, TEST_WINDOW_FILES_RUNS);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// How many of the pixels of the picture's top TEST_WINDOW_TEXT_ROWS rows,
// where the label and the text field are, aren't uiPanel.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalWindowTextDrawn(uint32* puiFrame, uint32 uiPanel)
{
	uint32	uiDrawn;
	int		x;
	int		y;

	uiDrawn = 0;
	for (y = 0; y < TEST_WINDOW_TEXT_ROWS; y++)
	{
		for (x = 0; x < TEST_WINDOW_WIDTH; x++)
		{
			if (TestKernalWindowPixel(puiFrame, x, y) != uiPanel)
			{
				uiDrawn++;
			}
		}
	}
	return uiDrawn;
}


//////////////////////////////////////////////////////////////////////////
//
// The window palette's entries between a text colour and its background
// (VIDEO_WINDOW_FIRST_EDGE on), which only smooth text is drawn in, as the
// Video Board shows them now: read while the window palette is loaded.
//
//////////////////////////////////////////////////////////////////////////
void TestKernalWindowEdgeColours(CHCP65VideoBoard* pcVideo, uint32* puiEdgeColours)
{
	int		i;

	static_assert(TEST_KERNAL_EDGE_COLOURS == 256 - VIDEO_WINDOW_FIRST_EDGE, "TEST_KERNAL_EDGE_COLOURS is the window palette's edges.");
	for (i = VIDEO_WINDOW_FIRST_EDGE; i < 256; i++)
	{
		puiEdgeColours[i - VIDEO_WINDOW_FIRST_EDGE] = TestKernalWindowEntry(pcVideo, (uint32)i);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// How many pixels of the picture's rectangle from xStart, yStart to xEnd,
// yEnd (not included) are an edge of text: one of puiEdgeColours
// (TestKernalWindowEdgeColours').
//
//////////////////////////////////////////////////////////////////////////
uint32 TestKernalWindowEdges(const uint32* puiEdgeColours, uint32* puiFrame, int xStart, int yStart, int xEnd, int yEnd)
{
	uint32	uiEdges;
	uint32	uiPixel;
	int		i;
	int		x;
	int		y;

	uiEdges = 0;
	for (y = yStart; y < yEnd; y++)
	{
		for (x = xStart; x < xEnd; x++)
		{
			uiPixel = TestKernalWindowPixel(puiFrame, x, y);
			for (i = 0; i < TEST_KERNAL_EDGE_COLOURS; i++)
			{
				if (puiEdgeColours[i] == uiPixel)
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
// WindowLib's components on the HCP65: wintest.exe with WINDOW_TEST_TEXT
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
	CTestKernalProfiler		cProfiler;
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
	uint32					uiDrawn;
	uint32					auiEdgeColours[TEST_KERNAL_EDGE_COLOURS];
	uint32					uiShownDrawn;
	uint64					uiShownCycles;
	uint64					uiTypedCycles;
	uint64					auiStageCycles[WINDOW_TEST_STAGES];
	int						iStep;
	int						iWait;
	int						i;

	if (!TestKernalPutWindowFiles(true))
	{
		AssertTrue(false);
		return;
	}
	TestKernalSetStartUp(TEST_HCP65_WINDOW_CARD_IMAGE, TEST_HCP65_WINDOW_PATH, WINDOW_TEST_TEXT, &uiStatus);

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

	if (szProfile)
	{
		cProfiler.Init(&cHCP65, TEST_WINDOW_DEBUG, TEST_WINDOW_MAP, "TestHCP65KernalWindow", TEST_HCP65_WINDOW_PATH);
	}

	puiFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	iStep = 0;
	iWait = 0;
	uiShownCycles = 0;
	uiTypedCycles = 0;
	uiShownDrawn = 0;
	uiDrawn = 0;
	memset(auiStageCycles, 0, sizeof(auiStageCycles));
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_WINDOW_TEXT_MAX_RUNS; i++)
	{
		if (szProfile)
		{
			//Counted in the program's process, from its start.
			cProfiler.Tick(TEST_WINDOW_RUN_CYCLES);
		}
		else
		{
			cHCP65.Run(TEST_WINDOW_RUN_CYCLES);
		}

		uiWidth = 0;
		uiHeight = 0;
		if ((iStep < 3) && pcVideo->GetFrame(puiFrame, 640, 480, &uiWidth, &uiHeight) && (uiWidth == 640) && (uiHeight == 480))
		{
			uiPanel = TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_Panel));
			uiBright = TestKernalWindowEntry(pcVideo, VIDEO_WINDOW_COLOUR(TC_BrightText));
			uiDrawn = TestKernalWindowTextDrawn(puiFrame, uiPanel);
			if ((iStep == 0) && cMouse.IsEnabled() && (uiPanel != uiBright) && (TestKernalWindowPixel(puiFrame, 319, 239) == uiPanel) && (TestKernalWindowPixel(puiFrame, 161, 123) == uiBright) &&
				(uiDrawn > TEST_WINDOW_TEXT_DRAWN))
			{
				//The window, with the label's and the field's pixels on the panel, the text's edges smooth: the
				//label's canvas is transparent, so its edges took their colours when it was drawn on the panel.
				TestKernalWindowEdgeColours(pcVideo, auiEdgeColours);
				AssertTrue(TestKernalWindowEdges(auiEdgeColours, puiFrame, 0, 0, TEST_WINDOW_WIDTH, TEST_WINDOW_TEXT_ROWS) > TEST_WINDOW_TEXT_EDGES);
				uiShownCycles = cHCP65.NumCycles();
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
		if ((sStatus.uiUserValue > 0) && (sStatus.uiUserValue < WINDOW_TEST_STAGES) && (auiStageCycles[sStatus.uiUserValue] == 0))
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
		if (cProfiler.Counts())
		{
			cProfiler.WriteReport(szProfile, TEST_WINDOW_PROFILE_MOST, TEST_WINDOW_PROFILE_PART);
		}
		cProfiler.Kill();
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
	TestKernalWindowBoxes(psKernal, WINDOW_TEST_LEND);
	TestKernalWindowView(psKernal);
	TestKernalWindowGuard(psKernal);
	TestKernalWindowFiles(psKernal);
	TestKernalWindowText(psKernal, NULL);
}


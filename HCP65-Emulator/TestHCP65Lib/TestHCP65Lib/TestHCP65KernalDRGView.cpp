#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65PS2Keyboard.h"
#include "HCP65Lib/HCP65PS2Mouse.h"
#include "HCP65Lib/HCP65Video.h"
#include "HCP65Lib/HCP65Graphics.h"
#include "HCP65Lib/HCP65Coprocessor.h"
#include "HCP65Lib/HCP65UART.h"
#include "HCP65Lib/HCP65UARTPrinter.h"
#include "BaseLib/FatImageFile.h"
#include "BaseLib/TextFile.h"
#include "BaseLib/StringHelper.h"
#include "TestHCP65KernalFrames.h"
#include "TestHCP65KernalCopies.h"
#include "TestHCP65KernalProfiler.h"
#include "Raster65Lib/Raster65Host.h"
#include "TestLib/Assert.h"
#include "Raster65Lib/Raster65.h"
#include "../../../DRGView/DRGView.h"
#include "TestHCP65Kernal.h"
#include "TestRaster65.h"
#include "TestWinHCP65.h"


#define TEST_DRGVIEW_CARD_IMAGE		TestKernalOutput("DRGViewCard.img")
#define TEST_DRGVIEW_MACHINE		TEST_HCP65_MACHINES _FS_ "DRGView.xml"
#define TEST_DRGVIEW_NO_COPROCESSORS_MACHINE	TEST_HCP65_MACHINES _FS_ "DRGViewNoCoprocessors.xml"
#define TEST_DRGVIEW_PROGRAM		".." _FS_ ".." _FS_ ".." _FS_ "DRGView" _FS_ "HCP65DRGView.vcxproj"
#define TEST_DRGVIEW_PATH			"\\drgview.exe"
#define TEST_DRGVIEW_DEBUG			TestKernalOutput("drgview.debug")	//TestKernalPutExe's,
#define TEST_DRGVIEW_MAP			TestKernalOutput("drgview.map")		//and its map.
#define TEST_DRGVIEW_HEAP			0x200000	//The heap it starts with (it grows by the kernal's banks): HCP65DRGView.vcxproj's UserHeapSize.
#define TEST_DRGVIEW_SCENE			".." _FS_ ".." _FS_ ".." _FS_ "DRGView" _FS_ "Scenes" _FS_ "GOOBER.DRG"
#define TEST_DRGVIEW_SCENE_PATH		"\\Scenes\\GOOBER.DRG"	//Not DRGView.cpp's DRG_VIEW_SCENE: the command line names it.
#define TEST_DRGVIEW_STRIP			TestKernalOutput("DRGViewStrip.drg")	//TestRaster65WriteStrip's,
#define TEST_DRGVIEW_STRIP_PATH		"\\Scenes\\STRIP.DRG"
#define TEST_DRGVIEW_STRIP_FITS		3000		//of a mesh that can be drawn, and that passed 64KB as it was cooked,
#define TEST_DRGVIEW_STRIP_TOO_BIG	4400		//and of one too big to be cooked.
#define TEST_DRGVIEW_FONT_FILE		TestKernalOutput("DRGViewInter12.font65")	//TestWinHCP65WriteSmallFontFile's,
#define TEST_DRGVIEW_FONT_PATH		"\\OS\\Fonts\\Inter12.font65"				//DRGView.cpp's DRG_VIEW_FONT,
#define TEST_DRGVIEW_THEME_FILE		TestKernalOutput("DRGViewJewelDark.theme")	//TestWinHCP65WriteThemeFile's,
#define TEST_DRGVIEW_THEME_PATH		"\\OS\\Themes\\JewelDark.theme"			//and its DRG_VIEW_THEME.
#define TEST_DRGVIEW_GEOMETRY		".." _FS_ ".." _FS_ ".." _FS_ "Libraries" _FS_ "Raster65Lib" _FS_ "Programs" _FS_ "Raster65Geometry" _FS_ "Raster65Geometry.vcxproj"
#define TEST_DRGVIEW_GEOMETRY_IMAGE	TestKernalOutput("r65geom.cop")
#define TEST_DRGVIEW_GEOMETRY_PATH	"\\R65GEOM.COP"
#define TEST_DRGVIEW_PIXELS			".." _FS_ ".." _FS_ ".." _FS_ "Libraries" _FS_ "Raster65Lib" _FS_ "Programs" _FS_ "Raster65Pixels" _FS_ "Raster65Pixels.vcxproj"
#define TEST_DRGVIEW_PIXELS_IMAGE	TestKernalOutput("r65pix.cop")
#define TEST_DRGVIEW_PIXELS_PATH	"\\R65PIX.COP"
#define TEST_DRGVIEW_SD				5			//The machine's sockets.
#define TEST_DRGVIEW_UART			3
#define TEST_DRGVIEW_COPROCESSORS	17
#define TEST_DRGVIEW_VIDEO			19
#define TEST_DRGVIEW_GRAPHICS		18
#define TEST_DRGVIEW_PS2			4
#define TEST_DRGVIEW_FITTED			4			//Coprocessors fitted on the machine's Coprocessor Board.
#define TEST_DRGVIEW_RUN_CYCLES		2000000
#define TEST_DRGVIEW_SHORT_RUN_CYCLES	125000	//A run while the scene opened again is awaited on the screen, where it is for less than a run.
#define TEST_DRGVIEW_MAX_RUNS		20000
#define TEST_DRGVIEW_POSE_WALK		((float32)DRG_VIEW_TEST_POSE / DRG_VIEW_POSES)		//How far through the walk the test's pose is.
#define TEST_DRGVIEW_SHOWN_FRAME	1			//the first after the first frame was painted (the window paints after the tick that drew it),
#define TEST_DRGVIEW_MENU_FRAME		3			//the first drawn after the View menu was opened (before the third frame) and painted.
#define TEST_DRGVIEW_STAGES			(DRG_VIEW_STAGE_WINDOW - DRG_VIEW_STAGE_READ + 1)
#define TEST_DRGVIEW_LOAD_STAGES	(DRG_VIEW_STAGE_LOAD - DRG_VIEW_STAGE_READ + 1)		//A scene's load's stages, the window's not among them.
#define TEST_DRGVIEW_FRAMES			(DRG_VIEW_TEST_FRAMES + DRG_VIEW_TEST_AGAIN_FRAMES)		//The first scene's frames and the second's.
#define TEST_DRGVIEW_AGAIN_FRAME	(DRG_VIEW_TEST_FRAMES + TEST_DRGVIEW_SHOWN_FRAME)		//The scene opened again, on the screen.
#define TEST_DRGVIEW_STATUS_WAIT	20000000	//The cycles into the second load's baking its stage is on the screen by (a tick each second).
#define TEST_DRGVIEW_CHOOSER_VALUES	(DRG_VIEW_CHOOSER_CLOSED - DRG_VIEW_CHOOSER_OPENING + 1)		//File > Open's chooser made, painted and closed.
#define TEST_DRGVIEW_CHOOSER_SHOWN	(DRG_VIEW_CHOOSER_SHOWN - DRG_VIEW_CHOOSER_OPENING)			//The value the chooser is on the screen at.
#define TEST_DRGVIEW_POINTER_X		300			//The pointer is moved past here, out of the way.
#define TEST_DRGVIEW_POINTER_Y		220
#define TEST_DRGVIEW_MOUSE_ACROSS	400			//The mouse's move that takes it there, once the program shows the pointer (the
													//kernal enabled the mouse at boot, and the program's start puts it in the middle).
#define TEST_DRGVIEW_MOUSE_DOWN		300
#define TEST_DRGVIEW_BAR_BOTTOM		30			//The frame's rows from here to the status line's are only the frame:
#define TEST_DRGVIEW_STATUS_TOP		222			//the menu bar is above, the status line from here down (the HCP65's theme, Inter 12).
#define TEST_DRGVIEW_MENU_LEFT		34			//Where the View menu opens, below its button, in the frame's pixels.
#define TEST_DRGVIEW_MENU_RIGHT		110
#define TEST_DRGVIEW_MENU_BOTTOM	56
#define TEST_DRGVIEW_BAR_EDGES		20			//The menu bar's text's smooth edges, at least (DRGViewerFixes F1: the theme's font is in its
													//text colour, which the palette pairs with the menu bar; white isn't).
#define TEST_DRGVIEW_MENU_EDGES		10			//And the open menu's,
#define TEST_DRGVIEW_VIEW_EDGES		20			//and the open View's on the bar, which is drawn in the hovered row's colour,
#define TEST_DRGVIEW_VIEW_LEFT		38			//from here
#define TEST_DRGVIEW_VIEW_RIGHT		78			//to here.
#define TEST_DRGVIEW_CONSOLE		TestKernalOutput("DRGViewConsole.txt")	//What the console wrote, through the UART.
#define TEST_DRGVIEW_PROFILE_PART	1000		//A call tree node is written if it is this part of the run or more.
#define TEST_DRGVIEW_PROFILE_MOST	150			//Functions in the report.
#define TEST_DRGVIEW_PROFILE_CHOOSER	"ShowChooser"	//The call tree from File > Open's chooser down is written on its own,
#define TEST_DRGVIEW_CHOOSER_PART	20000		//a node if it is this part of the chooser's cycles or more.
#define TEST_DRGVIEW_DRAG			50			//TestKernalDRGViewKeys's drag across, in pixels.
#define TEST_DRGVIEW_KEYS_FRAMES	4			//The frames waited for a change to be seen (a tick starts the frame two after the one it shows).
#define TEST_DRGVIEW_HELD_FRAMES	2			//The frames a key or button is held for: a tick reads what is down, so one pressed and let go between two is missed.
#define TEST_DRGVIEW_FRAME_FUNCTION	"_CDRGViewTick__Tick"	//TestKernalDRGViewFrames: a frame is from a call of it to the next,
#define TEST_DRGVIEW_FRAME_FIRST	4			//counted once this one is drawn,
#define TEST_DRGVIEW_FRAME_COUNT	20			//this many (the status line's rate is drawn again every 5 s),
#define TEST_DRGVIEW_FRAME_CYCLES	600000000	//in at most these cycles,
#define TEST_DRGVIEW_FRAME_PART		1000		//and what is this part of a frame or more is written.
#define TEST_DRGVIEW_FRAMES_EVERY	1250000		//With TEST_HCP65_DRGVIEW_FRAMES_MOUSE the mouse is moved every these cycles (20 a second),
#define TEST_DRGVIEW_FRAMES_MOVE	15			//this far across and down, and back the next time (DRGViewerFixes F2):
#define TEST_DRGVIEW_FRAMES_SCENE	"scene"		//from the middle of the view, where the pointer starts,
#define TEST_DRGVIEW_FRAMES_BAR		"bar"		//or from File, the pointer taken here first, to View and back.
#define TEST_DRGVIEW_FRAMES_FILE_X	25
#define TEST_DRGVIEW_FRAMES_FILE_Y	7
#define TEST_DRGVIEW_MOVING_FRAMES	20			//TestKernalDRGViewMoving: this many frames still, then as many with the mouse moved,
#define TEST_DRGVIEW_MOVING_SKIP	2			//these first let go by after it starts moving (a tick shows the frame two before),
#define TEST_DRGVIEW_MOVING_LOOK	50000		//the frame's value looked at this often,
#define TEST_DRGVIEW_MOVING_PROFILED	6			//With TEST_HCP65_DRGVIEW_MOVING_PROFILE, this many frames from TEST_HCP65_DRGVIEW_MOVING_FROM profiled,
#define TEST_DRGVIEW_MOVING_TENTHS	12			//and a moving frame at most these tenths of a still one (DRGViewerFixes F2, Q2).
#define TEST_DRGVIEW_PROGRESS_LEFT	((RASTER65_WIDTH - DRG_VIEW_PROGRESS_WIDTH) / 2)	//A load's bar, in the frame's pixels,
#define TEST_DRGVIEW_POINTER_TO_X	30			//TestKernalDRGViewPointer: where the pointer is taken, the view's bottom left,
#define TEST_DRGVIEW_POINTER_TO_Y	190
#define TEST_DRGVIEW_POINTER_LEFT	120			//and found, and the pointers counted: left of here,
#define TEST_DRGVIEW_POINTER_TOP	150			//found from this row to the status line.
#define TEST_DRGVIEW_POINTER_ACROSS	9			//A move: across for half of them, then back and
#define TEST_DRGVIEW_POINTER_UP		13			//up, each to a place no pointer has been,
#define TEST_DRGVIEW_POINTER_MOVES	18			//this many,
#define TEST_DRGVIEW_POINTER_SETTLE	12000000	//each after this long and so many more of
#define TEST_DRGVIEW_POINTER_PHASE	330000		//these (another part of a frame each time),
#define TEST_DRGVIEW_POINTER_LOOK	5000		//the screen looked at this often,
#define TEST_DRGVIEW_POINTER_MOST	50000000	//for this long at most.
#define TEST_DRGVIEW_POINTER_BLANKS	120			//The vertical blanks whose interrupts are timed,
#define TEST_DRGVIEW_POINTER_LATE	25000		//and one taken later than this counted (1 ms).
#define TEST_DRGVIEW_PROGRESS_Y		((TEST_DRGVIEW_BAR_BOTTOM + TEST_DRGVIEW_STATUS_TOP) / 2)	//and a row through its middle.
#define TEST_DRGVIEW_PROGRESS_STEPS	20			//The first load's bar is seen at this many widths or more,
#define TEST_DRGVIEW_PROGRESS_STILL	250000000	//and at none of them for longer than this, in cycles (10 s).
#define TEST_DRGVIEW_PROGRESS_FULL	(DRG_VIEW_PROGRESS_WIDTH * 9 / 10)		//The width each load's bar gets to at least.
#define TEST_DRGVIEW_KERNAL_MAP		TestKernalOutput("Kernal.map")
#define TEST_DRGVIEW_DRIVERS		".." _FS_ ".." _FS_ ".." _FS_ "Drivers" _FS_
#define TEST_DRGVIEW_DRIVER_OUTPUT	_FS_ "Output" _FS_ "HCP65C816" _FS_ "Release" _FS_


//What was seen of the bar that shows how far a load has got.
struct STestDRGViewBar
{
	int		iWidth;			//Its width when last seen, -1 before it is.
	int		iSteps;			//The widths it has been seen at.
	bool	bShrank;
	uint64	uiChanged;		//The cycles when it last changed,
	uint64	uiStill;		//and the most it has stayed the same for.
};


//////////////////////////////////////////////////////////////////////////
//
// Copies the blank SD card image to Output/DRGViewCard.img and puts
// drgview.exe, the drivers of its machine's boards, the console's font,
// the maths tables, the small Goober, the two coprocessor programs, and
// the window's font and theme, made here as the files WinHCP65Lib reads
// (TestWinHCP65WriteSmallFontFile and TestWinHCP65WriteThemeFile), on it.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalPutDRGViewFiles(void)
{
	static const char*	aszLibraries[] = { "StandardLib", "SupportLib", "InputLib", "WindowLib", "WinHCP65Lib", "Raster65Lib", NULL };

	return TestKernalCopyBlankCard(TEST_DRGVIEW_CARD_IMAGE) &&
		TestKernalPutExe(TEST_DRGVIEW_CARD_IMAGE, TEST_DRGVIEW_PATH, TEST_DRGVIEW_PROGRAM, aszLibraries, TEST_DRGVIEW_HEAP, true) &&
		TestKernalPutDriver(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) &&
		TestKernalPutDriver(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_GRAPHICS_DRIVER_PATH, TEST_HCP65_GRAPHICS_DRIVER) &&
		TestKernalPutDriver(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_PS2_DRIVER_PATH, TEST_HCP65_PS2_DRIVER) &&
		TestKernalPutDriver(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER) &&
		TestKernalPutDriver(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_COPROC_DRIVER_PATH, TEST_HCP65_COPROC_DRIVER) &&
		FatPutDiskFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_FONT_PATH, TEST_HCP65_FONT) &&
		TestKernalPutTables(TEST_DRGVIEW_CARD_IMAGE) &&
		FatPutDiskFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_DRGVIEW_SCENE_PATH, TEST_DRGVIEW_SCENE) &&
		TestKernalMakeCoprocessorImage(TEST_DRGVIEW_GEOMETRY, TEST_DRGVIEW_GEOMETRY_IMAGE, true) &&
		FatPutDiskFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_DRGVIEW_GEOMETRY_PATH, TEST_DRGVIEW_GEOMETRY_IMAGE) &&
		TestKernalMakeCoprocessorImage(TEST_DRGVIEW_PIXELS, TEST_DRGVIEW_PIXELS_IMAGE, true) &&
		FatPutDiskFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_DRGVIEW_PIXELS_PATH, TEST_DRGVIEW_PIXELS_IMAGE) &&
		TestWinHCP65WriteSmallFontFile(TEST_DRGVIEW_FONT_FILE) &&
		FatPutDiskFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_DRGVIEW_FONT_PATH, TEST_DRGVIEW_FONT_FILE) &&
		TestWinHCP65WriteThemeFile(TEST_DRGVIEW_THEME_FILE) &&
		FatPutDiskFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_DRGVIEW_THEME_PATH, TEST_DRGVIEW_THEME_FILE);
}


//////////////////////////////////////////////////////////////////////////
//
// The screen's pixel at the frame's x, y (the screen is 640 by 480, a
// frame pixel two by two of it).
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalDRGViewPixel(uint32* puiScreen, int x, int y)
{
	return puiScreen[(2 * y) * 640 + 2 * x] & 0xFFFFFF;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a screen pixel is text drawn in the font (white) or near it.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalDRGViewBright(uint32 uiPixel)
{
	return ((uiPixel & 0xFF) > 0xA0) && (((uiPixel >> 8) & 0xFF) > 0xA0) && (((uiPixel >> 16) & 0xFF) > 0xA0);
}


//////////////////////////////////////////////////////////////////////////
//
// The pixels in the frame's rectangle from x, y to xEnd, yEnd (not
// included) that are bright, and if puiOther isn't NULL those that differ
// from it.
//
//////////////////////////////////////////////////////////////////////////
static int TestKernalDRGViewCount(uint32* puiScreen, uint32* puiOther, int xStart, int yStart, int xEnd, int yEnd, int* piDiffering)
{
	int		x;
	int		y;
	int		iBright;

	iBright = 0;
	*piDiffering = 0;
	for (y = yStart; y < yEnd; y++)
	{
		for (x = xStart; x < xEnd; x++)
		{
			if (TestKernalDRGViewBright(TestKernalDRGViewPixel(puiScreen, x, y)))
			{
				iBright++;
			}
			if (puiOther && (TestKernalDRGViewPixel(puiScreen, x, y) != TestKernalDRGViewPixel(puiOther, x, y)))
			{
				(*piDiffering)++;
			}
		}
	}
	return iBright;
}


//////////////////////////////////////////////////////////////////////////
//
// How many pixels of a load's bar are done, or -1 if it isn't on the
// screen: across its place every pixel is the bar's blue and then the
// track's grey.
//
//////////////////////////////////////////////////////////////////////////
static int TestKernalDRGViewBarWidth(uint32* puiScreen)
{
	uint32	uiPixel;
	int		iBlue;
	int		iGreen;
	int		iRed;
	int		iWidth;
	int		x;

	iWidth = 0;
	for (x = 0; x < DRG_VIEW_PROGRESS_WIDTH; x++)
	{
		uiPixel = TestKernalDRGViewPixel(puiScreen, TEST_DRGVIEW_PROGRESS_LEFT + x, TEST_DRGVIEW_PROGRESS_Y);
		iBlue = uiPixel & 0xFF;
		iGreen = (uiPixel >> 8) & 0xFF;
		iRed = (uiPixel >> 16) & 0xFF;
		if ((iWidth == x) && (iBlue > 0xC0) && (iRed < 0x60))
		{
			iWidth++;
		}
		else if ((iBlue < 0x30) || (iBlue > 0x70) || (iGreen < 0x30) || (iGreen > 0x60) || (iRed < 0x30) || (iRed > 0x60))
		{
			return -1;
		}
	}
	return iWidth;
}


//////////////////////////////////////////////////////////////////////////
//
// A load's bar looked at.  TEST_HCP65_DRGVIEW_PROGRESS names a file each
// width is added to, with its cycles: the shares of a load (DRGView.cpp's
// DRG_VIEW_LOAD_READ and the rest) are checked against it.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewSeeBar(STestDRGViewBar* psBar, CHCP65VideoBoard* pcVideo, uint32* puiScreen, uint64 uiCycles)
{
	uint32	uiWidth;
	uint32	uiHeight;
	FILE*	pFile;
	int		iWidth;

	if (!pcVideo->GetFrame(puiScreen, 640, 480, &uiWidth, &uiHeight) || (uiWidth != 640) || (uiHeight != 480))
	{
		return;
	}
	iWidth = TestKernalDRGViewBarWidth(puiScreen);
	if (iWidth < 0)
	{
		return;
	}
	if ((psBar->iWidth >= 0) && (uiCycles - psBar->uiChanged > psBar->uiStill))
	{
		psBar->uiStill = uiCycles - psBar->uiChanged;
	}
	if (iWidth == psBar->iWidth)
	{
		return;
	}
	if (iWidth < psBar->iWidth)
	{
		psBar->bShrank = true;
	}
	psBar->iWidth = iWidth;
	psBar->iSteps++;
	psBar->uiChanged = uiCycles;
	if (getenv("TEST_HCP65_DRGVIEW_PROGRESS"))
	{
		pFile = fopen(getenv("TEST_HCP65_DRGVIEW_PROGRESS"), "a");
		if (pFile)
		{
			fprintf(pFile, "%llu %d\n", (unsigned long long)uiCycles, iWidth);
			fclose(pFile);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The first call tree node, depth first, whose label has szPart in it, or
// -1.
//
//////////////////////////////////////////////////////////////////////////
static int32 TestKernalDRGViewFindNode(CAsmProfile* pcProfile, uint32 uiNode, const char* szPart)
{
	SAsmCallTreeNode*	psNode;
	int32				iChild;
	int32				iFound;

	psNode = pcProfile->GetTreeNode(uiNode);
	if ((uiNode != ASM_TREE_ROOT) && StrIStr(pcProfile->GetTreeLabel(psNode->uiLabel), szPart))
	{
		return (int32)uiNode;
	}
	for (iChild = psNode->iFirstChild; iChild >= 0; iChild = pcProfile->GetTreeNode((uint32)iChild)->iNext)
	{
		iFound = TestKernalDRGViewFindNode(pcProfile, (uint32)iChild, szPart);
		if (iFound >= 0)
		{
			return iFound;
		}
	}
	return -1;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a direct colour pixel shows as black: no red,
// no green and blue's lowest level, or nothing drawn.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalDRGViewBlack(uint16 uiColour)
{
	return ((uiColour & 0x3FF) == 0) && ((uiColour >> 10) <= 4);
}


//////////////////////////////////////////////////////////////////////////
//
// szVariable names a file the 640 by 480 frame is written to, four bytes
// a pixel (blue, green, red, 255), to look at.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewWriteFrame(uint32* puiFrame, const char* szVariable)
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
// drgview.exe run with szArguments on szMachine fails: it exits with
// iExitCode, and if iValue isn't -1 the last value it put is iValue.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewFails(STestKernal* psKernal, const char* szMachine, const char* szArguments, int iExitCode, int iValue)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65PS2Board*			pcPS2;
	CHCP65PS2Keyboard		cKeyboard;
	CHCP65PS2Mouse			cMouse;
	STestKernalStatus		sStatus;
	char					szStartUp[96];
	int						i;

	snprintf(szStartUp, sizeof(szStartUp), "%s %s\r\n", TEST_DRGVIEW_PATH, szArguments);
	AssertTrue(FatPutFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)szStartUp, strlen(szStartUp)));
	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, szMachine))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_SD, HCP65_SD_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_PS2, HCP65_PS2_BOARD_NAME);
	cKeyboard.Init();
	cKeyboard.Attach(pcPS2->GetPort(0));
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	TestKernalStart(&cHCP65, psKernal);
	for (i = 0; i < TEST_DRGVIEW_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_DRGVIEW_RUN_CYCLES);
		TestKernalReadStatus(cHCP65.GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(iExitCode, sStatus.uiExitCode);
	if (iValue != -1)
	{
		AssertInt(iValue, sStatus.uiUserValue);
	}
	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// No coprocessor is left running: DRGView ends a scene, as it does
// everything but wait, with the next two frames on their way on all of
// them.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewStopped(CHCP65CoprocessorBoard* pcCoprocessors)
{
	int	i;

	for (i = 0; i < pcCoprocessors->NumFitted(); i++)
	{
		AssertFalse(pcCoprocessors->IsRunning(i));
	}
}


//////////////////////////////////////////////////////////////////////////
//
// drgview.exe given a strip of iVertices vertices, on the machine with no
// Coprocessor Board, exits with iExitCode.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewStrip(STestKernal* psKernal, int iVertices, int iExitCode)
{
	char	szArguments[64];

	AssertTrue(TestRaster65WriteStrip(TEST_DRGVIEW_STRIP, iVertices));
	AssertTrue(FatPutDiskFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_DRGVIEW_STRIP_PATH, TEST_DRGVIEW_STRIP));
	snprintf(szArguments, sizeof(szArguments), "\"%s\" %s", TEST_DRGVIEW_STRIP_PATH, DRG_VIEW_TEST);
	TestKernalDRGViewFails(psKernal, TEST_DRGVIEW_NO_COPROCESSORS_MACHINE, szArguments, iExitCode, -1);
}


//////////////////////////////////////////////////////////////////////////
//
// DRGView's error paths, the first scene's load failing once the window is
// up.  With no scene on its command line it reads
// DRG_VIEW_SCENE, \GOOBER.DRG, which isn't on the card (the test's Goober
// is in \Scenes), and exits with DRG_VIEW_NOT_READ.  On a machine with no
// Coprocessor Board it reads the scene, makes its tables and bakes the
// poses, then exits with DRG_VIEW_NO_COPROCESSORS, having put
// Raster65Host's error last: the first unit couldn't be opened, as there
// is no such board.  A scene whose mesh is nearly as big as can be drawn
// gets as far; one whose mesh is too big exits with DRG_VIEW_NOT_MADE.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewErrors(STestKernal* psKernal)
{
	char	szArguments[64];

	TestKernalDRGViewFails(psKernal, TEST_DRGVIEW_MACHINE, DRG_VIEW_TEST, DRG_VIEW_NOT_READ, -1);
	snprintf(szArguments, sizeof(szArguments), "\"%s\" %s", TEST_DRGVIEW_SCENE_PATH, DRG_VIEW_TEST);
	TestKernalDRGViewFails(psKernal, TEST_DRGVIEW_NO_COPROCESSORS_MACHINE, szArguments, DRG_VIEW_NO_COPROCESSORS, (RASTER65_HOST_NOT_OPENED << 8) | KERNAL_DEVICE_NOT_FOUND);
	TestKernalDRGViewStrip(psKernal, TEST_DRGVIEW_STRIP_FITS, DRG_VIEW_NO_COPROCESSORS);
	TestKernalDRGViewStrip(psKernal, TEST_DRGVIEW_STRIP_TOO_BIG, DRG_VIEW_NOT_MADE);
}


//////////////////////////////////////////////////////////////////////////
//
// drgview.exe without DRG_VIEW_TEST, driven by the keyboard and the mouse
// as a person would.  Space pauses the walk: two frames apart, the view
// is the same.  Cursor Right, held for two frames, turns him; so does a
// drag from the middle of the view (the pointer's start), the pointer then
// moved back to where it was so that only he has changed.  Esc ends it,
// with 0.  The view is the frame's rows between the menu bar and the
// status line (whose rate changes).
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewKeys(STestKernal* psKernal)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65PS2Board*			pcPS2;
	CHCP65VideoBoard*		pcVideo;
	CHCP65CoprocessorBoard*	pcCoprocessors;
	CHCP65PS2Keyboard		cKeyboard;
	CHCP65PS2Mouse			cMouse;
	STestKernalStatus		sStatus;
	char					szStartUp[96];
	uint32*					apuiFrames[4];
	uint32					uiWidth;
	uint32					uiHeight;
	uint16					uiValue;
	int						iFrame;
	int						iWaitFor;
	int						iStep;
	int						iSame;
	int						iTurned;
	int						iDragged;
	int						i;

	snprintf(szStartUp, sizeof(szStartUp), "%s \"%s\"\r\n", TEST_DRGVIEW_PATH, TEST_DRGVIEW_SCENE_PATH);
	AssertTrue(FatPutFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)szStartUp, strlen(szStartUp)));
	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_DRGVIEW_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_SD, HCP65_SD_NAME);
	pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_VIDEO, HCP65_VIDEO_BOARD_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_PS2, HCP65_PS2_BOARD_NAME);
	pcCoprocessors = (CHCP65CoprocessorBoard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_COPROCESSORS, HCP65_COPROCESSOR_BOARD_NAME);
	cKeyboard.Init();
	cKeyboard.Attach(pcPS2->GetPort(0));
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	for (i = 0; i < 4; i++)
	{
		apuiFrames[i] = (uint32*)malloc(640 * 480 * sizeof(uint32));
	}
	TestKernalStart(&cHCP65, psKernal);

	//Each step waits for the frame iWaitFor, then does its part: the frames are numbered from the first drawn.
	iFrame = -1;
	iWaitFor = 1;
	iStep = 0;
	for (i = 0; i < TEST_DRGVIEW_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_DRGVIEW_RUN_CYCLES);
		TestKernalReadStatus(cHCP65.GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
		uiValue = sStatus.uiUserValue;
		if ((uiValue & 0xFF00) == DRG_VIEW_STAGE_FRAME)
		{
			iFrame = uiValue & 0xFF;
		}
		if ((iFrame < iWaitFor) || (iStep > 9))
		{
			continue;
		}

		uiWidth = 0;
		uiHeight = 0;
		switch (iStep)
		{
		case 0:
			cKeyboard.Key("Space", true);
			break;
		case 1:
			cKeyboard.Key("Space", false);
			break;
		case 2:
		case 3:
		case 6:
		case 9:
			//The view, paused: before and after a frame, after the key's turn and after the drag's.
			AssertTrue(pcVideo->GetFrame(apuiFrames[(iStep == 9) ? 3 : ((iStep == 6) ? 2 : (iStep - 2))], 640, 480, &uiWidth, &uiHeight));
			if (iStep == 3)
			{
				cKeyboard.Key("Cursor Right", true);
			}
			else if (iStep == 6)
			{
				cMouse.Button(HCP65_PS2_MOUSE_LEFT, true);
			}
			else if (iStep == 9)
			{
				cKeyboard.Key("Escape", true);
			}
			break;
		case 4:
			cKeyboard.Key("Cursor Right", false);
			break;
		case 5:
			//Waiting for the turn to be painted.
			break;
		case 7:
			cMouse.Move(TEST_DRGVIEW_DRAG, 0);
			break;
		case 8:
			cMouse.Button(HCP65_PS2_MOUSE_LEFT, false);
			cMouse.Move(-TEST_DRGVIEW_DRAG, 0);
			break;
		}
		iWaitFor = iFrame + (((iStep == 2) || (iStep == 4) || (iStep == 8)) ? TEST_DRGVIEW_KEYS_FRAMES : TEST_DRGVIEW_HELD_FRAMES);
		iStep++;
	}

	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertInt(10, iStep);
	TestKernalDRGViewStopped(pcCoprocessors);
	TestKernalDRGViewCount(apuiFrames[1], apuiFrames[0], 0, TEST_DRGVIEW_BAR_BOTTOM, RASTER65_WIDTH, TEST_DRGVIEW_STATUS_TOP, &iSame);
	TestKernalDRGViewCount(apuiFrames[2], apuiFrames[1], 0, TEST_DRGVIEW_BAR_BOTTOM, RASTER65_WIDTH, TEST_DRGVIEW_STATUS_TOP, &iTurned);
	TestKernalDRGViewCount(apuiFrames[3], apuiFrames[2], 0, TEST_DRGVIEW_BAR_BOTTOM, RASTER65_WIDTH, TEST_DRGVIEW_STATUS_TOP, &iDragged);
	AssertInt(0, iSame);
	AssertTrue(iTurned > 100);
	AssertTrue(iDragged > 100);

	for (i = 0; i < 4; i++)
	{
		free(apuiFrames[i]);
	}
	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// TestKernalDRGViewMoving's TEST_HCP65_DRGVIEW_MOVING_PROFILE: every cycle
// of TEST_DRGVIEW_MOVING_PROFILED frames from here, the kernal's too, as
// TestKernalDRGViewFrames counts them, the mouse going on moving if it is
// given.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewMovingProfile(CHCP65* pcHCP65, CHCP65CoprocessorBoard* pcCoprocessors, CHCP65PS2Mouse* pcMouse, uint32 uiMoves, const char* szProfile)
{
	CTestKernalFrames	cFrames;
	SDebugProcess		sProcess;
	bool				bFound;
	uint32				ui;

	bFound = false;
	for (ui = 0; !bFound && (ui < pcHCP65->GetDebugPort()->NumProcesses()); ui++)
	{
		bFound = pcHCP65->GetDebugPort()->GetProcess(ui, &sProcess) && (StrIStr(sProcess.szName, "drgview") != NULL);
	}
	AssertTrue(bFound);
	cFrames.Init(pcHCP65, pcCoprocessors, TEST_DRGVIEW_MAP, TEST_DRGVIEW_KERNAL_MAP);
	cFrames.AddDriver("COPROC.DRV", TEST_DRGVIEW_DRIVERS "CoprocessorBoard" TEST_DRGVIEW_DRIVER_OUTPUT "COPROC.DRV.map");
	cFrames.AddDriver("VIDEO.DRV", NULL);
	cFrames.AddDriver("GRAPHICS.DRV", NULL);
	cFrames.AddDriver("PS2.DRV", NULL);
	if (pcMouse)
	{
		cFrames.MoveMouseAround(pcMouse, TEST_DRGVIEW_FRAMES_EVERY, TEST_DRGVIEW_FRAMES_MOVE, uiMoves);
	}
	AssertTrue(cFrames.Run(TEST_DRGVIEW_FRAME_FUNCTION, (uint8)sProcess.uiProcess, TEST_DRGVIEW_MOVING_PROFILED, TEST_DRGVIEW_FRAME_CYCLES));
	AssertTrue(cFrames.WriteReport(szProfile, TEST_DRGVIEW_FRAME_PART));
	cFrames.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer moving costs a frame little (DRGViewerFixes F2): drgview.exe
// showing the walk as a person sees it, TEST_DRGVIEW_MOVING_FRAMES frames
// with the pointer still, then as many with the mouse moved round an
// octagon about the middle of the view (TestKernalMouseAround: a step of
// TEST_DRGVIEW_FRAMES_MOVE every TEST_DRGVIEW_FRAMES_EVERY cycles, about
// two a frame, which moved to and fro could cancel between two reads of
// the mouse, DRGViewerFixes F4), at full speed, then as many still again.
// A moving frame is at most TEST_DRGVIEW_MOVING_TENTHS tenths of the
// still ones' mean; the status line's rate is laid out again every 5 s,
// so the moving frames have one update in them (F4).  The cycles are
// printed with TEST_HCP65_TIMES, and when it fails.  Then Esc.
//
// Its switches, for measuring what a frame costs:
// TEST_HCP65_DRGVIEW_MOVING runs it alone, "paused" stops the walk first
// (every frame of one pose); _EACH prints each frame's cycles; _MORE=n
// prints n more still frames after; _PROFILE=<report> profiles
// TEST_DRGVIEW_MOVING_PROFILED ticks from frame _FROM=n (CTestKernalFrames,
// which wants TEST_HCP65_MAP); _SHOT=<file> writes the screen at the end.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewMoving(STestKernal* psKernal)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65PS2Board*			pcPS2;
	CHCP65CoprocessorBoard*	pcCoprocessors;
	CHCP65PS2Keyboard		cKeyboard;
	CHCP65PS2Mouse			cMouse;
	STestKernalStatus		sStatus;
	char					szStartUp[96];
	uint16					uiValue;
	uint16					uiLast;
	uint64					uiStillStart;
	uint64					uiStill;
	uint64					uiStillAfter;
	uint64					uiStillMean;
	uint64					uiFrameStart;
	bool					bEach;
	const char*				szProfile;
	int						iProfileFrame;
	int						iMore;
	uint32*					puiShot;
	CHCP65VideoBoard*		pcVideo;
	uint32					uiWidth;
	uint32					uiHeight;
	uint64					uiMovingStart;
	uint64					uiMoving;
	uint64					uiNextMove;
	uint64					uiCountStart;
	uint32					uiMoves;
	int						iAcross;
	int						iDown;
	int						iFrames;
	bool					bStarted;
	bool					bMoving;
	bool					bWithin;
	int						i;

	snprintf(szStartUp, sizeof(szStartUp), "%s \"%s\"\r\n", TEST_DRGVIEW_PATH, TEST_DRGVIEW_SCENE_PATH);
	AssertTrue(FatPutFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)szStartUp, strlen(szStartUp)));
	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_DRGVIEW_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_SD, HCP65_SD_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_PS2, HCP65_PS2_BOARD_NAME);
	pcCoprocessors = (CHCP65CoprocessorBoard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_COPROCESSORS, HCP65_COPROCESSOR_BOARD_NAME);
	cKeyboard.Init();
	cKeyboard.Attach(pcPS2->GetPort(0));
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	TestKernalStart(&cHCP65, psKernal);

	//Until the frame TEST_DRGVIEW_FRAME_FIRST is drawn, as TestKernalDRGViewFrames counts from.
	bStarted = false;
	for (i = 0; (i < TEST_DRGVIEW_MAX_RUNS) && !bStarted; i++)
	{
		cHCP65.Run(TEST_DRGVIEW_RUN_CYCLES);
		TestKernalReadStatus(cHCP65.GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
		bStarted = ((sStatus.uiUserValue & 0xFF00) == DRG_VIEW_STAGE_FRAME) && ((sStatus.uiUserValue & 0xFF) >= TEST_DRGVIEW_FRAME_FIRST);
	}
	AssertTrue(bStarted);

	//The walk stopped (Space) with TEST_HCP65_DRGVIEW_MOVING=paused, so every frame is of the same pose.
	if (getenv("TEST_HCP65_DRGVIEW_MOVING") && (strcmp(getenv("TEST_HCP65_DRGVIEW_MOVING"), "paused") == 0))
	{
		cKeyboard.Key("Space", true);
		cHCP65.Run(TEST_DRGVIEW_RUN_CYCLES);
		cKeyboard.Key("Space", false);
		cHCP65.Run(TEST_DRGVIEW_RUN_CYCLES);
	}

	//Each frame is from one change of the frame's value to the next: still ones, then, once the mouse is moving and
	//TEST_DRGVIEW_MOVING_SKIP have gone by, moving ones, then once it has stopped and as many have gone by, still ones
	//again.  The walk's pose changes what a frame costs, so the moving ones are compared with the two still runs'
	//mean, either side of them.
	uiStill = 0;
	uiStillAfter = 0;
	uiMoving = 0;
	uiStillStart = 0;
	uiMovingStart = 0;
	uiNextMove = 0;
	uiMoves = 0;
	bMoving = false;
	iFrames = -1;
	uiLast = TestKernalCopiesUserValue(&cHCP65);
	uiCountStart = cHCP65.NumCycles();
	uiFrameStart = uiCountStart;
	bEach = getenv("TEST_HCP65_DRGVIEW_MOVING_EACH") != NULL;
	szProfile = getenv("TEST_HCP65_DRGVIEW_MOVING_PROFILE");
	iProfileFrame = getenv("TEST_HCP65_DRGVIEW_MOVING_FROM") ? atoi(getenv("TEST_HCP65_DRGVIEW_MOVING_FROM")) : 0;
	while (bStarted && (uiStillAfter == 0) && !cHCP65.IsStopped() && (cHCP65.NumCycles() - uiCountStart < 2 * TEST_DRGVIEW_FRAME_CYCLES))
	{
		cHCP65.Run(TEST_DRGVIEW_MOVING_LOOK);
		if (bMoving && (cHCP65.NumCycles() >= uiNextMove))
		{
			TestKernalMouseAround(uiMoves, TEST_DRGVIEW_FRAMES_MOVE, &iAcross, &iDown);
			cMouse.Move(iAcross, iDown);
			uiMoves++;
			uiNextMove += TEST_DRGVIEW_FRAMES_EVERY;
		}
		uiValue = TestKernalCopiesUserValue(&cHCP65);
		if ((uiValue == uiLast) || ((uiValue & 0xFF00) != DRG_VIEW_STAGE_FRAME))
		{
			continue;
		}
		uiLast = uiValue;
		iFrames++;
		if (bEach)
		{
			printf("DRGView's frame %d: %llu cycles, %u moves\n", iFrames, (unsigned long long)(cHCP65.NumCycles() - uiFrameStart), (unsigned)uiMoves);
			uiFrameStart = cHCP65.NumCycles();
		}
		if (szProfile && (iFrames == iProfileFrame))
		{
			TestKernalDRGViewMovingProfile(&cHCP65, pcCoprocessors, bMoving ? &cMouse : NULL, uiMoves, szProfile);
			break;
		}
		if (iFrames == 0)
		{
			uiStillStart = cHCP65.NumCycles();
		}
		else if (iFrames == TEST_DRGVIEW_MOVING_FRAMES)
		{
			uiStill = cHCP65.NumCycles() - uiStillStart;
			bMoving = true;
			uiNextMove = cHCP65.NumCycles();
		}
		else if (iFrames == TEST_DRGVIEW_MOVING_FRAMES + TEST_DRGVIEW_MOVING_SKIP)
		{
			uiMovingStart = cHCP65.NumCycles();
		}
		else if (iFrames == 2 * TEST_DRGVIEW_MOVING_FRAMES + TEST_DRGVIEW_MOVING_SKIP)
		{
			uiMoving = cHCP65.NumCycles() - uiMovingStart;
			bMoving = false;
		}
		else if (iFrames == 2 * TEST_DRGVIEW_MOVING_FRAMES + 2 * TEST_DRGVIEW_MOVING_SKIP)
		{
			uiStillStart = cHCP65.NumCycles();
		}
		else if (iFrames == 3 * TEST_DRGVIEW_MOVING_FRAMES + 2 * TEST_DRGVIEW_MOVING_SKIP)
		{
			uiStillAfter = cHCP65.NumCycles() - uiStillStart;
		}
	}
	if (szProfile && (iProfileFrame <= iFrames))
	{
		cMouse.Kill();
		cKeyboard.Kill();
		pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	AssertTrue(uiStill > 0);
	AssertTrue(uiMoving > 0);
	AssertTrue(uiStillAfter > 0);
	uiStillMean = (uiStill + uiStillAfter) / 2;
	bWithin = (uiMoving * 10) <= (uiStillMean * TEST_DRGVIEW_MOVING_TENTHS);
	if (!bWithin || getenv("TEST_HCP65_TIMES"))
	{
		printf("DRGView's frames: still %llu cycles before and %llu after, moving %llu (%u moves), %.2f times\n", (unsigned long long)(uiStill / TEST_DRGVIEW_MOVING_FRAMES),
			   (unsigned long long)(uiStillAfter / TEST_DRGVIEW_MOVING_FRAMES), (unsigned long long)(uiMoving / TEST_DRGVIEW_MOVING_FRAMES), (unsigned)uiMoves,
			   (uiStillMean > 0) ? (double)uiMoving / (double)uiStillMean : 0.0);
		fflush(stdout);
	}
	AssertTrue(bWithin);

	//With TEST_HCP65_DRGVIEW_MOVING_MORE, that many more frames' cycles are printed, still.
	iMore = getenv("TEST_HCP65_DRGVIEW_MOVING_MORE") ? atoi(getenv("TEST_HCP65_DRGVIEW_MOVING_MORE")) : 0;
	uiCountStart = cHCP65.NumCycles();
	while ((iMore > 0) && !cHCP65.IsStopped() && (cHCP65.NumCycles() - uiCountStart < 2 * TEST_DRGVIEW_FRAME_CYCLES))
	{
		cHCP65.Run(TEST_DRGVIEW_MOVING_LOOK);
		uiValue = TestKernalCopiesUserValue(&cHCP65);
		if ((uiValue == uiLast) || ((uiValue & 0xFF00) != DRG_VIEW_STAGE_FRAME))
		{
			continue;
		}
		uiLast = uiValue;
		iFrames++;
		iMore--;
		if (szProfile && (iFrames == iProfileFrame))
		{
			TestKernalDRGViewMovingProfile(&cHCP65, pcCoprocessors, NULL, uiMoves, szProfile);
			break;
		}
		printf("DRGView's frame %d: %llu cycles, %u moves\n", iFrames, (unsigned long long)(cHCP65.NumCycles() - uiFrameStart), (unsigned)uiMoves);
		uiFrameStart = cHCP65.NumCycles();
	}
	fflush(stdout);
	if (getenv("TEST_HCP65_DRGVIEW_MOVING_SHOT"))
	{
		//The screen then, its status line showing the rate, to look at.
		puiShot = (uint32*)malloc(640 * 480 * sizeof(uint32));
		pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_VIDEO, HCP65_VIDEO_BOARD_NAME);
		if (pcVideo->GetFrame(puiShot, 640, 480, &uiWidth, &uiHeight) && (uiWidth == 640) && (uiHeight == 480))
		{
			TestKernalDRGViewWriteFrame(puiShot, "TEST_HCP65_DRGVIEW_MOVING_SHOT");
		}
		free(puiShot);
	}

	cKeyboard.Key("Escape", true);
	for (i = 0; i < TEST_DRGVIEW_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_DRGVIEW_RUN_CYCLES);
		TestKernalReadStatus(cHCP65.GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}
	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(0, sStatus.uiExitCode);
	TestKernalDRGViewStopped(pcCoprocessors);

	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The screen's frame against the PC's (TestRaster65DrawGoober): the
// pixels that aren't black are the PC's, but for a few the W65C816's soft
// floats may move.  The menu bar, the status line and where the pointer
// is are left out.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewCheckGoober(uint32* puiFrame, const char* szWhich)
{
	uint16*	puiExpected;
	int		iCovered;
	int		iDiffering;
	bool	bExpected;
	bool	bShown;
	int		x;
	int		y;

	puiExpected = (uint16*)malloc(RASTER65_WIDTH * RASTER65_HEIGHT * sizeof(uint16));
	AssertTrue(TestRaster65DrawGoober(0.0f, TEST_DRGVIEW_POSE_WALK, DRG_VIEW_TEST_ANGLE, puiExpected));
	iCovered = 0;
	iDiffering = 0;
	for (y = 0; y < RASTER65_HEIGHT; y++)
	{
		for (x = 0; x < RASTER65_WIDTH; x++)
		{
			if (((x >= TEST_DRGVIEW_POINTER_X) && (y >= TEST_DRGVIEW_POINTER_Y)) || (y < TEST_DRGVIEW_BAR_BOTTOM) || (y >= TEST_DRGVIEW_STATUS_TOP))
			{
				continue;
			}
			bExpected = !TestKernalDRGViewBlack(puiExpected[y * RASTER65_WIDTH + x]);
			bShown = (puiFrame[(2 * y) * 640 + 2 * x] & 0xFFFFFF) != 0;
			if (bExpected)
			{
				iCovered++;
			}
			if (bExpected != bShown)
			{
				iDiffering++;
			}
		}
	}
	printf("DRGView: %s, %d pixels shown on the PC, %d different on the machine\n", szWhich, iCovered, iDiffering);
	AssertTrue(iCovered > 5000);
	AssertTrue(iDiffering * 50 < iCovered);
	free(puiExpected);
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's copies in TEST_DRGVIEW_FRAME_COUNT frames of the running
// program (CTestKernalCopies), a frame's share added to the end of
// szReport.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewCopies(STestKernal* psKernal, CHCP65* pcHCP65, CHCP65GraphicsBoard* pcGraphics, const char* szReport)
{
	CTestKernalCopies	cCopies;
	STestCopies			sCopies;
	FILE*				pFile;
	uint64				uiStart;
	uint32				uiFrames;
	uint16				uiValue;

	cCopies.Init(pcHCP65, pcGraphics, psKernal);
	uiValue = TestKernalCopiesUserValue(pcHCP65);
	uiFrames = 0;
	uiStart = pcHCP65->NumCycles();
	while ((uiFrames <= TEST_DRGVIEW_FRAME_COUNT) && (pcHCP65->NumCycles() - uiStart < TEST_DRGVIEW_FRAME_CYCLES) && !pcHCP65->IsStopped())
	{
		cCopies.Look();
		pcHCP65->Run(1);
		if (TestKernalCopiesUserValue(pcHCP65) != uiValue)
		{
			uiValue = TestKernalCopiesUserValue(pcHCP65);
			if (uiFrames == 0)
			{
				cCopies.Start();
			}
			uiFrames++;
		}
	}
	cCopies.Stop(&sCopies);
	AssertInt(TEST_DRGVIEW_FRAME_COUNT + 1, uiFrames);
	pFile = fopen(szReport, "a");
	AssertNotNull(pFile);
	if (pFile)
	{
		fprintf(pFile, "\nThe kernal's copies in main memory, a frame's:\n");
		CTestKernalCopies::WriteHeadings(pFile);
		CTestKernalCopies::Write(pFile, "DRGView's frame", &sCopies, TEST_DRGVIEW_FRAME_COUNT);
		fclose(pFile);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Where a frame goes, the kernal's part too: drgview.exe showing the walk
// as a person sees it, TEST_DRGVIEW_FRAME_COUNT of its frames counted
// (CTestKernalFrames) and written to szReport, with the copies in as many
// more (TestKernalDRGViewCopies), then Esc.  The drivers' maps are
// hcp65build's, so they must be built from the same source.
// TEST_HCP65_DRGVIEW_FRAMES_MOUSE moves the mouse to and fro while they are
// counted: TEST_DRGVIEW_FRAMES_SCENE about the middle of the view,
// TEST_DRGVIEW_FRAMES_BAR between File and View (DRGViewerFixes F2).
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewFrames(STestKernal* psKernal, const char* szReport)
{
	const char*				szMouse;
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65PS2Board*			pcPS2;
	CHCP65CoprocessorBoard*	pcCoprocessors;
	CHCP65PS2Keyboard		cKeyboard;
	CHCP65PS2Mouse			cMouse;
	CTestKernalFrames		cFrames;
	STestKernalStatus		sStatus;
	SDebugProcess			sProcess;
	char					szStartUp[96];
	bool					bCounted;
	bool					bFound;
	size					ui;
	int						i;

	szMouse = getenv("TEST_HCP65_DRGVIEW_FRAMES_MOUSE");
	if (szMouse && (strcmp(szMouse, TEST_DRGVIEW_FRAMES_SCENE) != 0) && (strcmp(szMouse, TEST_DRGVIEW_FRAMES_BAR) != 0))
	{
		printf("TEST_HCP65_DRGVIEW_FRAMES_MOUSE is %s or %s, not %s\n", TEST_DRGVIEW_FRAMES_SCENE, TEST_DRGVIEW_FRAMES_BAR, szMouse);
		fflush(stdout);
		AssertTrue(false);
		return;
	}
	snprintf(szStartUp, sizeof(szStartUp), "%s \"%s\"\r\n", TEST_DRGVIEW_PATH, TEST_DRGVIEW_SCENE_PATH);
	AssertTrue(FatPutFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)szStartUp, strlen(szStartUp)));
	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_DRGVIEW_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_SD, HCP65_SD_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_PS2, HCP65_PS2_BOARD_NAME);
	pcCoprocessors = (CHCP65CoprocessorBoard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_COPROCESSORS, HCP65_COPROCESSOR_BOARD_NAME);
	cKeyboard.Init();
	cKeyboard.Attach(pcPS2->GetPort(0));
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	TestKernalStart(&cHCP65, psKernal);

	bCounted = false;
	for (i = 0; i < TEST_DRGVIEW_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_DRGVIEW_RUN_CYCLES);
		TestKernalReadStatus(cHCP65.GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
		if (bCounted || ((sStatus.uiUserValue & 0xFF00) != DRG_VIEW_STAGE_FRAME) || ((sStatus.uiUserValue & 0xFF) < TEST_DRGVIEW_FRAME_FIRST))
		{
			continue;
		}

		bCounted = true;
		bFound = false;
		for (ui = 0; !bFound && (ui < cHCP65.GetDebugPort()->NumProcesses()); ui++)
		{
			bFound = cHCP65.GetDebugPort()->GetProcess(ui, &sProcess) && (StrIStr(sProcess.szName, "drgview") != NULL);
		}
		AssertTrue(bFound);
		cFrames.Init(&cHCP65, pcCoprocessors, TEST_DRGVIEW_MAP, TEST_DRGVIEW_KERNAL_MAP);
		cFrames.AddDriver("COPROC.DRV", TEST_DRGVIEW_DRIVERS "CoprocessorBoard" TEST_DRGVIEW_DRIVER_OUTPUT "COPROC.DRV.map");
		cFrames.AddDriver("VIDEO.DRV", NULL);
		cFrames.AddDriver("GRAPHICS.DRV", NULL);
		cFrames.AddDriver("PS2.DRV", NULL);
		if (szMouse && (strcmp(szMouse, TEST_DRGVIEW_FRAMES_BAR) == 0))
		{
			cMouse.Move(TEST_DRGVIEW_FRAMES_FILE_X - RASTER65_WIDTH / 2, TEST_DRGVIEW_FRAMES_FILE_Y - RASTER65_HEIGHT / 2);
			cHCP65.Run(TEST_DRGVIEW_POINTER_SETTLE);
		}
		if (szMouse)
		{
			cFrames.MoveMouse(&cMouse, TEST_DRGVIEW_FRAMES_EVERY, TEST_DRGVIEW_FRAMES_MOVE, TEST_DRGVIEW_FRAMES_MOVE);
		}
		AssertTrue(cFrames.Run(TEST_DRGVIEW_FRAME_FUNCTION, (uint8)sProcess.uiProcess, TEST_DRGVIEW_FRAME_COUNT, TEST_DRGVIEW_FRAME_CYCLES));
		AssertTrue(cFrames.WriteReport(szReport, TEST_DRGVIEW_FRAME_PART));
		cFrames.Kill();
		TestKernalDRGViewCopies(psKernal, &cHCP65, (CHCP65GraphicsBoard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_GRAPHICS, HCP65_GRAPHICS_NAME), szReport);
		cKeyboard.Key("Escape", true);
	}
	if (!bCounted)
	{
		printf("DRGView exited with %d, last putting $%04X; state %d, boot result %d\n", sStatus.uiExitCode, sStatus.uiUserValue, sStatus.uiState, sStatus.uiBootResult);
		fflush(stdout);
	}
	AssertTrue(bCounted);
	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(0, sStatus.uiExitCode);

	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer's top left on the screen, from the first bright pixel in
// the frame's rows yStart to yEnd left of xEnd (its inside's first pixel
// is one across and two down: the kernal's arrow, VideoBoardPointer.cpp).
// False if there is none.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalDRGViewFindPointer(uint32* puiScreen, int xEnd, int yStart, int yEnd, int* piX, int* piY)
{
	int	x;
	int	y;

	for (y = yStart; y < yEnd; y++)
	{
		for (x = 0; x < xEnd; x++)
		{
			if (TestKernalDRGViewBright(TestKernalDRGViewPixel(puiScreen, x, y)))
			{
				*piX = x - 1;
				*piY = y - 2;
				return true;
			}
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// How late the pointer is: drgview.exe showing the walk as a person sees
// it, the pointer taken to the view's bottom left, where he isn't, and
// moved TEST_DRGVIEW_POINTER_MOVES times, each to a place no pointer has
// been and at another part of a frame: the cycles from the mouse's movement
// to the pointer's pixels being shown where it went (and that it went as
// far as the mouse did), and how many pointers are on the screen afterwards
// (one left behind in the other frame is a second).  Then, an instruction
// at a time, how long the Video Board's interrupt waits to be taken in
// TEST_DRGVIEW_POINTER_BLANKS vertical blanks (the kernal has I set in its
// calls, so that is how late anything done at a blank is).  Written to
// szReport (TEST_HCP65_DRGVIEW_POINTER), then Esc.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewPointer(STestKernal* psKernal, const char* szReport)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65PS2Board*			pcPS2;
	CHCP65VideoBoard*		pcVideo;
	CHCP65PS2Keyboard		cKeyboard;
	CHCP65PS2Mouse			cMouse;
	STestKernalStatus		sStatus;
	char					szStartUp[96];
	uint32*					puiScreen;
	uint32					uiWidth;
	uint32					uiHeight;
	FILE*					pFile;
	bool					bMeasured;
	bool					bFound;
	bool					bPending;
	uint64					uiStart;
	uint64					uiCycles;
	uint64					uiTotal;
	uint64					uiLeast;
	uint64					uiMost;
	uint64					uiPendingStart;
	uint64					uiPendingTotal;
	uint64					uiPendingMost;
	uint64					uiFramesStart;
	uint32					uiBlanks;
	uint32					uiLate;
	uint16					uiValue;
	uint16					uiFrames;
	int						iMoves;
	int						iWrong;
	int						iExpected;
	int						iAcross;
	int						iDown;
	int						iExpectedY;
	int						iBright;
	int						iOnePointer;
	int						iMostPointers;
	int						iDiffering;
	int						iCount;
	uint64					uiSeen;
	bool					bShown;
	int						x;
	int						y;
	int						i;
	int						j;

	snprintf(szStartUp, sizeof(szStartUp), "%s \"%s\"\r\n", TEST_DRGVIEW_PATH, TEST_DRGVIEW_SCENE_PATH);
	AssertTrue(FatPutFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)szStartUp, strlen(szStartUp)));
	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_DRGVIEW_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_SD, HCP65_SD_NAME);
	pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_VIDEO, HCP65_VIDEO_BOARD_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_PS2, HCP65_PS2_BOARD_NAME);
	cKeyboard.Init();
	cKeyboard.Attach(pcPS2->GetPort(0));
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	puiScreen = (uint32*)malloc(640 * 480 * sizeof(uint32));
	pFile = fopen(szReport, "w");
	AssertNotNull(pFile);
	TestKernalStart(&cHCP65, psKernal);

	bMeasured = false;
	for (i = 0; (i < TEST_DRGVIEW_MAX_RUNS) && pFile; i++)
	{
		cHCP65.Run(TEST_DRGVIEW_RUN_CYCLES);
		TestKernalReadStatus(cHCP65.GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, &sStatus);
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
		if (bMeasured || ((sStatus.uiUserValue & 0xFF00) != DRG_VIEW_STAGE_FRAME) || ((sStatus.uiUserValue & 0xFF) < TEST_DRGVIEW_FRAME_FIRST))
		{
			continue;
		}
		bMeasured = true;

		//The pointer from the middle of the screen to the view's bottom left.
		cMouse.Move(TEST_DRGVIEW_POINTER_TO_X - RASTER65_WIDTH / 2, TEST_DRGVIEW_POINTER_TO_Y - RASTER65_HEIGHT / 2);
		cHCP65.Run(TEST_DRGVIEW_POINTER_SETTLE);
		AssertTrue(pcVideo->GetFrame(puiScreen, 640, 480, &uiWidth, &uiHeight));
		bFound = TestKernalDRGViewFindPointer(puiScreen, TEST_DRGVIEW_POINTER_LEFT, TEST_DRGVIEW_POINTER_TOP, TEST_DRGVIEW_STATUS_TOP, &x, &y);
		AssertTrue(bFound);
		fprintf(pFile, "The pointer, sent to %d, %d: at %d, %d\n\n", TEST_DRGVIEW_POINTER_TO_X, TEST_DRGVIEW_POINTER_TO_Y, bFound ? x : -1, bFound ? y : -1);
		fprintf(pFile, "From the mouse's movement to the pointer shown there (the host's cycles, 20MHz):\n");
		fprintf(pFile, "| Move | Cycles | Milliseconds | Where | Pointers on the screen after |\n|---|---|---|---|---|\n");

		//a and b: each move at another part of a frame.
		uiTotal = 0;
		uiLeast = ~(uint64)0;
		uiMost = 0;
		iMoves = 0;
		iWrong = 0;
		iExpected = x;
		iExpectedY = y;
		iMostPointers = 0;
		iOnePointer = TestKernalDRGViewCount(puiScreen, NULL, 0, TEST_DRGVIEW_BAR_BOTTOM, TEST_DRGVIEW_POINTER_LEFT, TEST_DRGVIEW_STATUS_TOP, &iDiffering);
		iOnePointer = (iOnePointer > 0) ? iOnePointer : 1;
		uiFrames = 0;
		uiValue = TestKernalCopiesUserValue(&cHCP65);
		uiFramesStart = cHCP65.NumCycles();
		for (j = 0; bFound && (j < TEST_DRGVIEW_POINTER_MOVES) && !cHCP65.IsStopped(); j++)
		{
			for (uiCycles = 0; uiCycles < TEST_DRGVIEW_POINTER_SETTLE + (uint64)j * TEST_DRGVIEW_POINTER_PHASE; uiCycles += TEST_DRGVIEW_POINTER_LOOK)
			{
				cHCP65.Run(TEST_DRGVIEW_POINTER_LOOK);
				if (TestKernalCopiesUserValue(&cHCP65) != uiValue)
				{
					uiValue = TestKernalCopiesUserValue(&cHCP65);
					uiFrames++;
				}
			}
			//Each move is to a place no pointer has been: one left behind in the other frame isn't taken for it.
			iAcross = (j < TEST_DRGVIEW_POINTER_MOVES / 2) ? TEST_DRGVIEW_POINTER_ACROSS : -TEST_DRGVIEW_POINTER_ACROSS;
			iDown = (j < TEST_DRGVIEW_POINTER_MOVES / 2) ? 0 : -TEST_DRGVIEW_POINTER_UP;
			iExpected += iAcross;
			iExpectedY += iDown;
			uiStart = cHCP65.NumCycles();
			cMouse.Move(iAcross, iDown);
			bShown = false;
			while (!bShown && (cHCP65.NumCycles() - uiStart < TEST_DRGVIEW_POINTER_MOST) && !cHCP65.IsStopped())
			{
				cHCP65.Run(TEST_DRGVIEW_POINTER_LOOK);
				if (TestKernalCopiesUserValue(&cHCP65) != uiValue)
				{
					uiValue = TestKernalCopiesUserValue(&cHCP65);
					uiFrames++;
				}
				bShown = pcVideo->GetFrame(puiScreen, 640, 480, &uiWidth, &uiHeight) &&
						TestKernalDRGViewBright(TestKernalDRGViewPixel(puiScreen, iExpected + 1, iExpectedY + 2));
			}
			uiCycles = cHCP65.NumCycles() - uiStart;

			//The pointers on the screen from then on: more than one is one left behind in a frame.
			iBright = 0;
			for (uiSeen = 0; uiSeen < TEST_DRGVIEW_POINTER_SETTLE; uiSeen += TEST_DRGVIEW_POINTER_LOOK * 20)
			{
				cHCP65.Run(TEST_DRGVIEW_POINTER_LOOK * 20);
				if (pcVideo->GetFrame(puiScreen, 640, 480, &uiWidth, &uiHeight))
				{
					iCount = TestKernalDRGViewCount(puiScreen, NULL, 0, TEST_DRGVIEW_BAR_BOTTOM, TEST_DRGVIEW_POINTER_LEFT, TEST_DRGVIEW_STATUS_TOP, &iDiffering);
					iBright = (iCount > iBright) ? iCount : iBright;
				}
			}
			iMostPointers = (iBright / iOnePointer > iMostPointers) ? iBright / iOnePointer : iMostPointers;
			if (bShown)
			{
				iMoves++;
				uiTotal += uiCycles;
				uiLeast = (uiCycles < uiLeast) ? uiCycles : uiLeast;
				uiMost = (uiCycles > uiMost) ? uiCycles : uiMost;
			}
			else
			{
				iWrong++;
			}
			fprintf(pFile, "| %d | %llu | %.1f | %d, %d%s | %d |\n", j, (unsigned long long)uiCycles, (double)uiCycles / 25000.0, iExpected, iExpectedY, bShown ? "" : " (not shown there)", iBright / iOnePointer);
		}
		uiCycles = cHCP65.NumCycles() - uiFramesStart;
		AssertInt(TEST_DRGVIEW_POINTER_MOVES, iMoves);
		if (iMoves > 0)
		{
			fprintf(pFile, "\n%d moves shown where the mouse went, %d not: least %.1f ms, mean %.1f ms, most %.1f ms\n", iMoves, iWrong,
					(double)uiLeast / 25000.0, (double)uiTotal / (double)iMoves / 25000.0, (double)uiMost / 25000.0);
			fprintf(pFile, "At most %d pointers on the screen at once (a pointer is %d bright pixels)\n", iMostPointers, iOnePointer);
		}
		if (uiFrames > 0)
		{
			fprintf(pFile, "%u frames meanwhile, %.1f ms each, %.1f a second\n", (unsigned)uiFrames, (double)uiCycles / (double)uiFrames / 25000.0,
					25000000.0 * (double)uiFrames / (double)uiCycles);
		}

		//d: how long the Video Board's interrupt waits to be taken, an instruction at a time.
		uiBlanks = 0;
		uiLate = 0;
		uiPendingTotal = 0;
		uiPendingMost = 0;
		uiPendingStart = 0;
		bPending = false;
		uiStart = cHCP65.NumCycles();
		while ((uiBlanks < TEST_DRGVIEW_POINTER_BLANKS) && (cHCP65.NumCycles() - uiStart < TEST_DRGVIEW_FRAME_CYCLES) && !cHCP65.IsStopped())
		{
			cHCP65.Run(1);
			if (pcVideo->IsInterrupting() && !bPending)
			{
				bPending = true;
				uiPendingStart = cHCP65.NumCycles();
			}
			else if (!pcVideo->IsInterrupting() && bPending)
			{
				bPending = false;
				uiCycles = cHCP65.NumCycles() - uiPendingStart;
				uiBlanks++;
				uiPendingTotal += uiCycles;
				uiPendingMost = (uiCycles > uiPendingMost) ? uiCycles : uiPendingMost;
				uiLate += (uiCycles > TEST_DRGVIEW_POINTER_LATE) ? 1 : 0;
			}
		}
		uiCycles = cHCP65.NumCycles() - uiStart;
		AssertInt(TEST_DRGVIEW_POINTER_BLANKS, (int)uiBlanks);
		if (uiBlanks > 0)
		{
			fprintf(pFile, "\nThe Video Board's interrupt, from asked to taken, in %u vertical blanks (%.1f ms apart):\n", (unsigned)uiBlanks, (double)uiCycles / (double)uiBlanks / 25000.0);
			fprintf(pFile, "mean %.0f cycles (%.3f ms), most %llu cycles (%.2f ms), %u over %d cycles (%.1f ms)\n", (double)uiPendingTotal / (double)uiBlanks,
					(double)uiPendingTotal / (double)uiBlanks / 25000.0, (unsigned long long)uiPendingMost, (double)uiPendingMost / 25000.0, (unsigned)uiLate,
					TEST_DRGVIEW_POINTER_LATE, (double)TEST_DRGVIEW_POINTER_LATE / 25000.0);
		}
		cKeyboard.Key("Escape", true);
	}
	AssertTrue(bMeasured);
	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(0, sStatus.uiExitCode);

	if (pFile)
	{
		fclose(pFile);
	}
	free(puiScreen);
	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// DRGView on the HCP65: drgview.exe on the DRGView machine makes its
// window, then reads the small Goober from the card (from \Scenes, as its
// command line says), makes his tables and bakes his walk on its loader's
// thread, loads the coprocessors, and draws DRG_VIEW_TEST_FRAMES frames of
// one pose.  Then File > Open's chooser opens him again: while he loads the
// status line shows the loader's stage, and once he has loaded he is drawn
// DRG_VIEW_TEST_AGAIN_FRAMES times and it exits.  Both times the screen
// shows him where the PC draws him (TestKernalDRGViewCheckGoober).  While
// each loads, a bar in the middle of the view shows how far it has got: it
// only grows, gets nearly to its end, and is gone once he is shown.  Each
// stage's cycles, both loads', and the window's ticks while each loaded are
// printed with TEST_HCP65_TIMES, and TEST_HCP65_DRGVIEW_FRAME names a file
// for the screen.
//
// TEST_HCP65_DRGVIEW_PROFILE names a file: the program is profiled from
// its start to its end, through the debugger as TestHCP65KernalWindow's
// text is, and the report of its functions is written to the file and its
// call tree to the file with ".tree" after it, File > Open's chooser's part
// of the tree, in more detail, to the file with ".chooser" after it.  It
// runs many times slower.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalDRGView(STestKernal* psKernal)
{
	CHCP65					cHCP65;
	CTestMainboard			cMainboard;
	CHCP65SDCard*			pcSDCard;
	CHCP65PS2Board*			pcPS2;
	CHCP65VideoBoard*		pcVideo;
	CHCP65CoprocessorBoard*	pcCoprocessors;
	CHCP65UARTBoard*		pcUART;
	CHCP65UARTPrinter		cPrinter;
	FILE*					pfConsole;
	char					acConsole[2048];
	size_t					uiConsole;
	const char*				szAt;
	char					szStartUp[96];
	CHCP65PS2Keyboard		cKeyboard;
	CHCP65PS2Mouse			cMouse;
	CTestKernalProfiler		cProfiler;
	CChars					szTree;
	int32					iNode;
	FILE*					pFile;
	const char*				szProfile;
	STestKernalStatus		sStatus;
	uint8*					puiRAM;
	uint32*					puiFrame;
	uint32*					puiMenuFrame;
	bool					bMenuCaptured;
	uint32*					puiChooserFrame;
	bool					bChooserCaptured;
	uint32*					puiBarFrame;
	STestDRGViewBar			asBars[2];
	uint32*					puiLoadingFrame;
	bool					bLoadingCaptured;
	uint32*					puiAgainFrame;
	bool					bAgainCaptured;
	bool					bAgainStopped;
	uint32					uiRunCycles;
	uint64					auiAgainCycles[TEST_DRGVIEW_LOAD_STAGES];
	int						aiLoadTicks[2];
	int						iLoads;
	uint64					auiChooserCycles[TEST_DRGVIEW_CHOOSER_VALUES];
	int						iBright;
	int						iChanged;
	uint32					uiEdges;
	uint32					auiEdgeColours[TEST_KERNAL_EDGE_COLOURS];
	uint32					uiStatus;
	uint32					uiWidth;
	uint32					uiHeight;
	uint64					auiStageCycles[TEST_DRGVIEW_STAGES];
	uint64					auiFrameCycles[TEST_DRGVIEW_FRAMES];
	uint16					uiValue;
	bool					bMoved;
	int						iMismatches;
	bool					bCaptured;
	int						iPointerX;
	int						iPointerY;
	uint8					uiTaken;
	int						i;

	if (!TestKernalPutDRGViewFiles())
	{
		AssertTrue(false);
		return;
	}
	if (getenv("TEST_HCP65_DRGVIEW_POINTER"))
	{
		TestKernalDRGViewPointer(psKernal, getenv("TEST_HCP65_DRGVIEW_POINTER"));
		return;
	}
	if (getenv("TEST_HCP65_DRGVIEW_FRAMES"))
	{
		TestKernalDRGViewFrames(psKernal, getenv("TEST_HCP65_DRGVIEW_FRAMES"));
		return;
	}
	if (getenv("TEST_HCP65_DRGVIEW_MOVING"))
	{
		TestKernalDRGViewMoving(psKernal);
		return;
	}

	//The console is sent to the UART too ("console uart"), for its start-up lines.  The scene is
	//named on the command line, quoted.
	snprintf(szStartUp, sizeof(szStartUp), "%s \"%s\" %s\r\nconsole uart\r\n", TEST_DRGVIEW_PATH, TEST_DRGVIEW_SCENE_PATH, DRG_VIEW_TEST);
	AssertTrue(FatPutFileOnImage(TEST_DRGVIEW_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)szStartUp, strlen(szStartUp)));
	uiStatus = TEST_KERNAL_STATUS_ADDRESS;

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_DRGVIEW_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_SD, HCP65_SD_NAME);
	pcVideo = (CHCP65VideoBoard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_VIDEO, HCP65_VIDEO_BOARD_NAME);
	TestKernalBoard(&cMainboard, TEST_DRGVIEW_GRAPHICS, HCP65_GRAPHICS_NAME);
	pcCoprocessors = (CHCP65CoprocessorBoard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_COPROCESSORS, HCP65_COPROCESSOR_BOARD_NAME);
	pcPS2 = (CHCP65PS2Board*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_PS2, HCP65_PS2_BOARD_NAME);
	AssertInt(TEST_DRGVIEW_FITTED, pcCoprocessors->NumFitted());
	cKeyboard.Init();
	cKeyboard.Attach(pcPS2->GetPort(0));
	cMouse.Init();
	cMouse.Attach(pcPS2->GetPort(1));
	pcUART = (CHCP65UARTBoard*)TestKernalBoard(&cMainboard, TEST_DRGVIEW_UART, HCP65_UART_NAME);
	pfConsole = fopen(TEST_DRGVIEW_CONSOLE, "w+b");
	AssertNotNull(pfConsole);
	cPrinter.Init(pfConsole);
	cPrinter.Attach(pcUART->GetTTL());
	TestKernalStart(&cHCP65, psKernal);

	szProfile = getenv("TEST_HCP65_DRGVIEW_PROFILE");
	if (szProfile && (szProfile[0] == '\0'))
	{
		szProfile = NULL;
	}
	if (szProfile)
	{
		cProfiler.Init(&cHCP65, TEST_DRGVIEW_DEBUG, TEST_DRGVIEW_MAP, "TestHCP65KernalDRGView", TEST_DRGVIEW_PATH);
	}

	puiFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	puiMenuFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	bMenuCaptured = false;
	puiChooserFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	bChooserCaptured = false;
	puiBarFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	memset(asBars, 0, sizeof(asBars));
	asBars[0].iWidth = -1;
	asBars[1].iWidth = -1;
	puiLoadingFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	bLoadingCaptured = false;
	puiAgainFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	bAgainCaptured = false;
	bAgainStopped = false;
	memset(auiAgainCycles, 0, sizeof(auiAgainCycles));
	aiLoadTicks[0] = -1;
	aiLoadTicks[1] = -1;
	iLoads = 0;
	memset(auiChooserCycles, 0, sizeof(auiChooserCycles));
	memset(auiStageCycles, 0, sizeof(auiStageCycles));
	memset(auiFrameCycles, 0, sizeof(auiFrameCycles));
	bMoved = false;
	iMismatches = -1;
	bCaptured = false;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_DRGVIEW_MAX_RUNS; i++)
	{
		//The scene opened again is drawn DRG_VIEW_TEST_AGAIN_FRAMES times, then the window closes: the frame's value
		//that says it is on the screen is there for less than a run, and a run that began before it and ended after
		//the window closed never saw it.  So the runs are short from the second load's end until it is captured.
		uiRunCycles = ((aiLoadTicks[1] >= 0) && !bAgainCaptured) ? TEST_DRGVIEW_SHORT_RUN_CYCLES : TEST_DRGVIEW_RUN_CYCLES;
		if (szProfile)
		{
			//Counted in the program's process, from its start.
			cProfiler.Tick(uiRunCycles);
		}
		else
		{
			cHCP65.Run(uiRunCycles);
		}
		if (!bMoved && cHCP65.GetDebugPort()->GetPointerPlace(&iPointerX, &iPointerY, &uiTaken))
		{
			cMouse.Move(TEST_DRGVIEW_MOUSE_ACROSS, TEST_DRGVIEW_MOUSE_DOWN);
			bMoved = true;
		}

		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		uiValue = sStatus.uiUserValue;
		if ((uiValue >= DRG_VIEW_STAGE_READ) && (uiValue < DRG_VIEW_STAGE_READ + TEST_DRGVIEW_STAGES) && (auiStageCycles[uiValue - DRG_VIEW_STAGE_READ] == 0))
		{
			auiStageCycles[uiValue - DRG_VIEW_STAGE_READ] = cHCP65.NumCycles();
		}
		if ((uiValue >= DRG_VIEW_STAGE_FRAME) && (uiValue < DRG_VIEW_STAGE_FRAME + TEST_DRGVIEW_FRAMES) && (auiFrameCycles[uiValue - DRG_VIEW_STAGE_FRAME] == 0))
		{
			auiFrameCycles[uiValue - DRG_VIEW_STAGE_FRAME] = cHCP65.NumCycles();
		}

		//The second load's stages, once the chooser has closed, and the window's ticks while each load ran (each put at
		//the load's end, and gone by the next run, so maybe not read).
		if ((auiChooserCycles[TEST_DRGVIEW_CHOOSER_VALUES - 1] != 0) && (uiValue >= DRG_VIEW_STAGE_READ) && (uiValue < DRG_VIEW_STAGE_READ + TEST_DRGVIEW_LOAD_STAGES) && (auiAgainCycles[uiValue - DRG_VIEW_STAGE_READ] == 0))
		{
			auiAgainCycles[uiValue - DRG_VIEW_STAGE_READ] = cHCP65.NumCycles();
		}
		if (!bAgainStopped && (auiAgainCycles[0] != 0))
		{
			//The first scene's frames on their way were stopped before the second began to load.
			bAgainStopped = true;
			AssertTrue(auiAgainCycles[DRG_VIEW_STAGE_COPROCESSORS - DRG_VIEW_STAGE_READ] == 0);
			TestKernalDRGViewStopped(pcCoprocessors);
		}
		if (((uiValue & 0xFF00) == DRG_VIEW_LOAD_TICKS) && (iLoads < 2))
		{
			iLoads = (auiChooserCycles[TEST_DRGVIEW_CHOOSER_VALUES - 1] != 0) ? 1 : 0;
			aiLoadTicks[iLoads] = uiValue & 0xFF;
		}
		if ((uiValue & 0xFF00) == DRG_VIEW_REDRAW_CHECKED)
		{
			//Put as the window closes, so the last frame's value may have gone before it was read.
			iMismatches = uiValue & 0xFF;
			if (auiFrameCycles[TEST_DRGVIEW_FRAMES - 1] == 0)
			{
				auiFrameCycles[TEST_DRGVIEW_FRAMES - 1] = cHCP65.NumCycles();
			}
		}

		//The screen once the first frame has been painted: the window paints after the tick that drew a frame, so until
		//the second frame's value the view may not be on the screen yet.  The second may be being painted over it, the
		//same: every test frame is the same pose from the same angle.
		uiWidth = 0;
		uiHeight = 0;
		if (!bCaptured && (auiFrameCycles[TEST_DRGVIEW_SHOWN_FRAME] != 0) && pcVideo->GetFrame(puiFrame, 640, 480, &uiWidth, &uiHeight) && (uiWidth == 640) && (uiHeight == 480))
		{
			bCaptured = true;
			TestKernalWindowEdgeColours(pcVideo, auiEdgeColours);
			TestKernalDRGViewWriteFrame(puiFrame, "TEST_HCP65_DRGVIEW_FRAME");
		}
		if ((uiValue >= DRG_VIEW_CHOOSER_OPENING) && (uiValue < DRG_VIEW_CHOOSER_OPENING + TEST_DRGVIEW_CHOOSER_VALUES) && (auiChooserCycles[uiValue - DRG_VIEW_CHOOSER_OPENING] == 0))
		{
			auiChooserCycles[uiValue - DRG_VIEW_CHOOSER_OPENING] = cHCP65.NumCycles();
		}
		if ((uiValue == DRG_VIEW_CHOOSER_OPENING) && (auiFrameCycles[DRG_VIEW_TEST_FRAMES - 1] == 0))
		{
			//The first scene's last frame's value, put just before the chooser's, may have gone before it was read.
			auiFrameCycles[DRG_VIEW_TEST_FRAMES - 1] = cHCP65.NumCycles();
		}

		//File > Open's chooser once it has painted, a second window over the first.
		if (!bChooserCaptured && (auiChooserCycles[TEST_DRGVIEW_CHOOSER_SHOWN] != 0) && (auiChooserCycles[TEST_DRGVIEW_CHOOSER_SHOWN + 1] == 0) && pcVideo->GetFrame(puiChooserFrame, 640, 480, &uiWidth, &uiHeight) && (uiWidth == 640) && (uiHeight == 480))
		{
			bChooserCaptured = true;
			TestKernalDRGViewWriteFrame(puiChooserFrame, "TEST_HCP65_DRGVIEW_CHOOSER_FRAME");
		}
		if (!bMenuCaptured && (auiFrameCycles[TEST_DRGVIEW_MENU_FRAME] != 0) && pcVideo->GetFrame(puiMenuFrame, 640, 480, &uiWidth, &uiHeight) && (uiWidth == 640) && (uiHeight == 480))
		{
			bMenuCaptured = true;
			TestKernalDRGViewWriteFrame(puiMenuFrame, "TEST_HCP65_DRGVIEW_MENU_FRAME");
		}

		//Each load's bar, from its first stage to its first frame.
		if ((auiStageCycles[0] != 0) && (auiFrameCycles[0] == 0))
		{
			TestKernalDRGViewSeeBar(&asBars[0], pcVideo, puiBarFrame, cHCP65.NumCycles());
		}
		else if ((auiAgainCycles[0] != 0) && (auiFrameCycles[DRG_VIEW_TEST_FRAMES] == 0))
		{
			TestKernalDRGViewSeeBar(&asBars[1], pcVideo, puiBarFrame, cHCP65.NumCycles());
		}

		//The second load well into its baking: the status line shows the stage (G2).  Then the scene opened again, once
		//its first frame has been painted.
		if (!bLoadingCaptured && (auiAgainCycles[DRG_VIEW_STAGE_BAKE - DRG_VIEW_STAGE_READ] != 0) && (auiAgainCycles[DRG_VIEW_STAGE_COPROCESSORS - DRG_VIEW_STAGE_READ] == 0) &&
			(cHCP65.NumCycles() - auiAgainCycles[DRG_VIEW_STAGE_BAKE - DRG_VIEW_STAGE_READ] >= TEST_DRGVIEW_STATUS_WAIT) && pcVideo->GetFrame(puiLoadingFrame, 640, 480, &uiWidth, &uiHeight) && (uiWidth == 640) && (uiHeight == 480))
		{
			bLoadingCaptured = true;
			TestKernalDRGViewWriteFrame(puiLoadingFrame, "TEST_HCP65_DRGVIEW_LOADING_FRAME");
		}
		if (!bAgainCaptured && (auiFrameCycles[TEST_DRGVIEW_AGAIN_FRAME] != 0) && pcVideo->GetFrame(puiAgainFrame, 640, 480, &uiWidth, &uiHeight) && (uiWidth == 640) && (uiHeight == 480))
		{
			bAgainCaptured = true;
			TestKernalDRGViewWriteFrame(puiAgainFrame, "TEST_HCP65_DRGVIEW_AGAIN_FRAME");
		}
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("drgview run %d: state %d, exit %d, value $%04X\n", i, sStatus.uiState, sStatus.uiExitCode, uiValue);
			fflush(stdout);
		}
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}

	if ((sStatus.uiExitCode != 0) || (sStatus.uiState != TEST_KERNAL_STATE_BOOT_EXITED))
	{
		//DRGView.cpp's DRG_VIEW_*, and what it put last: the stage it was in, or Raster65Host's error and result; or
		//the kernal's state and its boot result (a KERNAL_LOAD_* if drgview.exe couldn't be loaded).
		printf("DRGView exited with %d, last putting $%04X; state %d, boot result %d\n", sStatus.uiExitCode, sStatus.uiUserValue, sStatus.uiState, sStatus.uiBootResult);
		fflush(stdout);
	}
	//The timings and the profile before the asserts, so that a run failing one still gives them: a build that loads on
	//the window's thread (DRGView.cpp's DRG_VIEW_LOAD_HERE, a measure) can't show the loading status line.
	if (getenv("TEST_HCP65_TIMES"))
	{
		//To the nearest run, TEST_DRGVIEW_RUN_CYCLES.  The window comes first (DRG_VIEW_STAGE_WINDOW, the stages' last).
		printf("DRGView, cycles: the start-up (booting, loading it, and its start before main) %llu, the window %llu, reading the scene %llu, the mesh's tables %llu, baking %llu, the coprocessors %llu, the mesh to them and the first frame %llu, the second frame %llu\n",
			(unsigned long long)auiStageCycles[5], (unsigned long long)(auiStageCycles[0] - auiStageCycles[5]), (unsigned long long)(auiStageCycles[1] - auiStageCycles[0]),
			(unsigned long long)(auiStageCycles[2] - auiStageCycles[1]), (unsigned long long)(auiStageCycles[3] - auiStageCycles[2]),
			(unsigned long long)(auiStageCycles[4] - auiStageCycles[3]), (unsigned long long)(auiFrameCycles[0] - auiStageCycles[4]),
			(unsigned long long)(auiFrameCycles[1] - auiFrameCycles[0]));
		printf("DRGView, cycles: the third frame %llu (the View menu opened before it), the fourth %llu, the fifth %llu (with the partial paints checked)\n", (unsigned long long)(auiFrameCycles[2] - auiFrameCycles[1]), (unsigned long long)(auiFrameCycles[3] - auiFrameCycles[2]), (unsigned long long)(auiFrameCycles[4] - auiFrameCycles[3]));
		printf("DRGView, cycles: opened again, reading the scene %llu, the mesh's tables %llu, baking %llu, the coprocessors %llu, the mesh to them and the first frame %llu; the window's ticks while each loaded %d and %d\n",
			(unsigned long long)(auiAgainCycles[1] - auiAgainCycles[0]), (unsigned long long)(auiAgainCycles[2] - auiAgainCycles[1]), (unsigned long long)(auiAgainCycles[3] - auiAgainCycles[2]),
			(unsigned long long)(auiAgainCycles[4] - auiAgainCycles[3]), (unsigned long long)(auiFrameCycles[DRG_VIEW_TEST_FRAMES] - auiAgainCycles[4]), aiLoadTicks[0], aiLoadTicks[1]);
		printf("DRGView, cycles: the chooser made and painted %llu, its next tick and closing %llu\n", (unsigned long long)(auiChooserCycles[1] - auiChooserCycles[0]), (unsigned long long)(auiChooserCycles[2] - auiChooserCycles[1]));
	}
	if (szProfile && cProfiler.Counts())
	{
		cProfiler.WriteReport(szProfile, TEST_DRGVIEW_PROFILE_MOST, TEST_DRGVIEW_PROFILE_PART);
	}
	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	TestKernalDRGViewStopped(pcCoprocessors);
	AssertTrue(bCaptured);
	AssertTrue(bMenuCaptured);
	AssertTrue(bChooserCaptured);
	AssertTrue(bLoadingCaptured);
	AssertTrue(bAgainCaptured);
	AssertTrue(bAgainStopped);
	for (i = 0; i < TEST_DRGVIEW_CHOOSER_VALUES; i++)
	{
		AssertTrue(auiChooserCycles[i] != 0);
	}

	//Each stage of both loads was seen, in order: the window first, then the loader's, then the coprocessors'.
	for (i = 0; i < TEST_DRGVIEW_LOAD_STAGES; i++)
	{
		AssertTrue(auiStageCycles[DRG_VIEW_STAGE_WINDOW - DRG_VIEW_STAGE_READ] < auiStageCycles[i]);
		AssertTrue(auiAgainCycles[i] != 0);
		if (i > 0)
		{
			AssertTrue(auiStageCycles[i - 1] < auiStageCycles[i]);
			AssertTrue(auiAgainCycles[i - 1] < auiAgainCycles[i]);
		}
	}

	//The window paints partially; from the menu opening on, the program checked each partial paint
	//against drawing all of it, and none differed.
	AssertInt(0, iMismatches);

	if (szProfile)
	{
		if (cProfiler.Counts())
		{
			iNode = TestKernalDRGViewFindNode(cProfiler.GetProfile(), ASM_TREE_ROOT, TEST_DRGVIEW_PROFILE_CHOOSER);
			AssertTrue(iNode >= 0);
			if (iNode >= 0)
			{
				szTree.Init(szProfile)->Append(".chooser");
				pFile = fopen(szTree.Text(), "w");
				AssertNotNull(pFile);
				if (pFile)
				{
					TestKernalWriteProfileTree(pFile, cProfiler.GetProfile(), (uint32)iNode, 0, cProfiler.GetProfile()->GetTreeNode((uint32)iNode)->ulliCycles / TEST_DRGVIEW_CHOOSER_PART);
					fclose(pFile);
				}
				szTree.Kill();
			}
		}
		cProfiler.Kill();
	}

	for (i = 0; i < 2; i++)
	{
		printf("DRGView: load %d's bar seen at %d widths, the last %d of %d, the same for at most %llu cycles\n", i + 1, asBars[i].iSteps, asBars[i].iWidth, DRG_VIEW_PROGRESS_WIDTH, (unsigned long long)asBars[i].uiStill);
		AssertFalse(asBars[i].bShrank);
		AssertTrue(asBars[i].iWidth >= TEST_DRGVIEW_PROGRESS_FULL);
	}

	//The second load's paints are each checked against drawing all of the window, so its bar moves less often.
	AssertTrue(asBars[0].iSteps >= TEST_DRGVIEW_PROGRESS_STEPS);
	AssertTrue(asBars[0].uiStill <= TEST_DRGVIEW_PROGRESS_STILL);
	if (bCaptured && bAgainCaptured)
	{
		AssertInt(-1, TestKernalDRGViewBarWidth(puiFrame));
		AssertInt(-1, TestKernalDRGViewBarWidth(puiAgainFrame));
	}

	//The PC's frame, and which of its pixels show: the screen's are the same but for a few.  The scene opened again is
	//drawn the same, its status line the file's name again.
	if (bAgainCaptured)
	{
		TestKernalDRGViewCheckGoober(puiAgainFrame, "opened again");
	}
	if (bCaptured)
	{
		TestKernalDRGViewCheckGoober(puiFrame, "first");

		//The menu bar's File and View, and the status line's file name, drawn over the frame.
		iBright = TestKernalDRGViewCount(puiFrame, NULL, 0, 0, RASTER65_WIDTH, TEST_DRGVIEW_BAR_BOTTOM, &iChanged);
		uiEdges = TestKernalWindowEdges(auiEdgeColours, puiFrame, 0, 0, RASTER65_WIDTH, TEST_DRGVIEW_BAR_BOTTOM);
		printf("DRGView: %d bright pixels in the menu bar and %d smooth edges,", iBright, (int)uiEdges);
		AssertTrue(iBright > 20);
		AssertTrue(uiEdges > TEST_DRGVIEW_BAR_EDGES);
		iBright = TestKernalDRGViewCount(puiFrame, NULL, 0, TEST_DRGVIEW_STATUS_TOP, TEST_DRGVIEW_POINTER_X, RASTER65_HEIGHT, &iChanged);
		printf(" %d in the status line", iBright);
		AssertTrue(iBright > 20);

		//The View menu, opened over the frame: its Pause is drawn where the view was.
		if (bMenuCaptured)
		{
			iBright = TestKernalDRGViewCount(puiMenuFrame, puiFrame, TEST_DRGVIEW_MENU_LEFT, TEST_DRGVIEW_BAR_BOTTOM, TEST_DRGVIEW_MENU_RIGHT, TEST_DRGVIEW_MENU_BOTTOM, &iChanged);
			uiEdges = TestKernalWindowEdges(auiEdgeColours, puiMenuFrame, TEST_DRGVIEW_MENU_LEFT, TEST_DRGVIEW_BAR_BOTTOM, TEST_DRGVIEW_MENU_RIGHT, TEST_DRGVIEW_MENU_BOTTOM);
			printf(", and the menu %d bright, %d changed, %d smooth edges", iBright, iChanged, (int)uiEdges);
			AssertTrue(iBright > 10);
			AssertTrue(iChanged > 100);
			AssertTrue(uiEdges > TEST_DRGVIEW_MENU_EDGES);
			uiEdges = TestKernalWindowEdges(auiEdgeColours, puiMenuFrame, TEST_DRGVIEW_VIEW_LEFT, 0, TEST_DRGVIEW_VIEW_RIGHT, TEST_DRGVIEW_BAR_BOTTOM);
			printf(", the open View %d", (int)uiEdges);
			AssertTrue(uiEdges > TEST_DRGVIEW_VIEW_EDGES);
		}
		printf("\n");
	}

	//While the second load bakes, the status line shows the loader's stage in place of the file's name (G2).
	if (bCaptured && bLoadingCaptured)
	{
		iBright = TestKernalDRGViewCount(puiLoadingFrame, puiFrame, 0, TEST_DRGVIEW_STATUS_TOP, TEST_DRGVIEW_POINTER_X, RASTER65_HEIGHT, &iChanged);
		printf("DRGView: loading, the status line %d bright, %d changed\n", iBright, iChanged);
		AssertTrue(iBright > 20);
		AssertTrue(iChanged > 20);
	}
	if (bCaptured && bAgainCaptured)
	{
		TestKernalDRGViewCount(puiAgainFrame, puiFrame, 0, TEST_DRGVIEW_STATUS_TOP, TEST_DRGVIEW_POINTER_X, RASTER65_HEIGHT, &iChanged);
		AssertInt(0, iChanged);
	}

	//The chooser, the screen's size in the HCP65's theme (question (v)), over all of the window: most of the screen
	//changed, its text (the Goober's file, its buttons) bright on the panel.
	if (bCaptured && bChooserCaptured)
	{
		iBright = TestKernalDRGViewCount(puiChooserFrame, puiFrame, 0, 0, RASTER65_WIDTH, RASTER65_HEIGHT, &iChanged);
		printf("DRGView: the chooser %d bright, %d of the screen's %d pixels changed\n", iBright, iChanged, RASTER65_WIDTH * RASTER65_HEIGHT);
		AssertTrue(iBright > 200);
		AssertTrue(iChanged > RASTER65_WIDTH * RASTER65_HEIGHT / 2);
	}

	//The start-up's lines, in order, on the console: the window, then the scene's load, then the
	//second's.
	cPrinter.Flush();
	cPrinter.Detach();
	uiConsole = 0;
	if (pfConsole)
	{
		fflush(pfConsole);
		rewind(pfConsole);
		uiConsole = fread(acConsole, 1, sizeof(acConsole) - 1, pfConsole);
	}
	acConsole[uiConsole] = '\0';
	szAt = strstr(acConsole, "Making the window");
	AssertNotNull(szAt);
	for (i = 0; i < 2; i++)
	{
		szAt = szAt ? strstr(szAt, "Reading the scene") : NULL;
		AssertNotNull(szAt);
		szAt = szAt ? strstr(szAt, "Making the mesh's tables") : NULL;
		AssertNotNull(szAt);
		szAt = szAt ? strstr(szAt, "Baking the walk's poses") : NULL;
		AssertNotNull(szAt);
		szAt = szAt ? strstr(szAt, "Loading the coprocessors") : NULL;
		AssertNotNull(szAt);
		szAt = szAt ? strstr(szAt, "Giving them the mesh") : NULL;
		AssertNotNull(szAt);
	}
	cPrinter.Kill();
	if (pfConsole)
	{
		fclose(pfConsole);
	}

	free(puiAgainFrame);
	free(puiLoadingFrame);
	free(puiBarFrame);
	free(puiChooserFrame);
	free(puiMenuFrame);
	free(puiFrame);
	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();

	TestKernalDRGViewErrors(psKernal);
	TestKernalDRGViewKeys(psKernal);
	TestKernalDRGViewMoving(psKernal);
}

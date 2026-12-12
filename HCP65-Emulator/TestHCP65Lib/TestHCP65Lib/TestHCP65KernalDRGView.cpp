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
#include "AssemblerLib/AsmProfile.h"
#include "Assembler65Lib/Asm65ProfileRecorder.h"
#include "Assembler65Lib/Asm65ProfiledCore.h"
#include "ThreadLib/SharedMemoryChannel.h"
#include "EmulatorDebugLib/DebugServer.h"
#include "EmulatorDebugLib/DebugClient.h"
#include "HCP65Lib/HCP65DebugTarget.h"
#include "TestLib/Assert.h"
#include "Raster65Lib/Raster65.h"
#include "TestHCP65Kernal.h"
#include "TestRaster65.h"
#include "TestWinHCP65.h"


#define TEST_DRGVIEW_CARD_IMAGE		TestKernalOutput("DRGViewCard.img")
#define TEST_DRGVIEW_MACHINE		TEST_HCP65_MACHINES _FS_ "DRGView.xml"
#define TEST_DRGVIEW_PROGRAM		".." _FS_ ".." _FS_ ".." _FS_ "DRGView" _FS_ "HCP65DRGView.vcxproj"
#define TEST_DRGVIEW_PATH			"\\drgview.exe"
#define TEST_DRGVIEW_DEBUG			TestKernalOutput("drgview.debug")	//TestKernalPutExe's,
#define TEST_DRGVIEW_MAP			TestKernalOutput("drgview.map")		//and its map.
#define TEST_DRGVIEW_HEAP			0x200000	//The heap it starts with (it grows by the kernal's banks): HCP65DRGView.vcxproj's UserHeapSize.
#define TEST_DRGVIEW_SCENE			".." _FS_ ".." _FS_ ".." _FS_ "DRGView" _FS_ "Scenes" _FS_ "GOOBER.DRG"
#define TEST_DRGVIEW_SCENE_PATH		"\\Scenes\\GOOBER.DRG"	//Not DRGView.cpp's DRG_VIEW_SCENE: the command line names it.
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
#define TEST_DRGVIEW_UART			6
#define TEST_DRGVIEW_COPROCESSORS	4
#define TEST_DRGVIEW_VIDEO			16
#define TEST_DRGVIEW_GRAPHICS		17
#define TEST_DRGVIEW_PS2			18
#define TEST_DRGVIEW_RUN_CYCLES		2000000
#define TEST_DRGVIEW_MAX_RUNS		20000
#define TEST_DRGVIEW_NOT_READ		6			//DRGView.cpp's DRG_VIEW_NOT_READ.
#define TEST_DRGVIEW_ARGUMENT		"-test"		//DRGView.cpp's DRG_VIEW_TEST,
#define TEST_DRGVIEW_POSE_WALK		0.375f		//its pose, DRG_VIEW_TEST_POSE of DRG_VIEW_POSES,
#define TEST_DRGVIEW_ANGLE			0.35f		//its DRG_VIEW_TEST_ANGLE
#define TEST_DRGVIEW_FRAMES			5			//and its DRG_VIEW_TEST_FRAMES,
#define TEST_DRGVIEW_SHOWN_FRAME	1			//the first after the first frame was painted (the window paints after the tick that drew it),
#define TEST_DRGVIEW_MENU_FRAME		3			//the first drawn after the View menu was opened (before the third frame) and painted.
#define TEST_DRGVIEW_STAGE_FIRST	0x5101		//DRG_VIEW_STAGE_READ,
#define TEST_DRGVIEW_STAGES			6			//to DRG_VIEW_STAGE_WINDOW,
#define TEST_DRGVIEW_STAGE_FRAME	0x5200		//and DRG_VIEW_STAGE_FRAME.
#define TEST_DRGVIEW_REDRAW_CHECKED	0x5300		//DRG_VIEW_REDRAW_CHECKED: the partial paints checked, and how many differed.
#define TEST_DRGVIEW_CHOOSER_FIRST	0x5401		//DRG_VIEW_CHOOSER_OPENING, then _SHOWN and _CLOSED:
#define TEST_DRGVIEW_CHOOSER_VALUES	3			//File > Open's chooser made, painted and closed.
#define TEST_DRGVIEW_CHOOSER_SHOWN	1			//The value the chooser is on the screen at.
#define TEST_DRGVIEW_POINTER_X		300			//The pointer is moved past here, out of the way.
#define TEST_DRGVIEW_POINTER_Y		220
#define TEST_DRGVIEW_BAR_BOTTOM		30			//The frame's rows from here to the status line's are only the frame:
#define TEST_DRGVIEW_STATUS_TOP		222			//the menu bar is above, the status line from here down (the HCP65's theme, Inter 12).
#define TEST_DRGVIEW_MENU_LEFT		34			//Where the View menu opens, below its button, in the frame's pixels.
#define TEST_DRGVIEW_MENU_RIGHT		110
#define TEST_DRGVIEW_MENU_BOTTOM	56
#define TEST_DRGVIEW_CONSOLE		TestKernalOutput("DRGViewConsole.txt")	//What the console wrote, through the UART.
#define TEST_DRGVIEW_PROFILE_PART	1000		//A call tree node is written if it is this part of the run or more.
#define TEST_DRGVIEW_PROFILE_MOST	150			//Functions in the report.
#define TEST_DRGVIEW_PROFILE_CHOOSER	"ShowChooser"	//The call tree from File > Open's chooser down is written on its own,
#define TEST_DRGVIEW_CHOOSER_PART	20000		//a node if it is this part of the chooser's cycles or more (DRGViewPlan D-5).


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
// Whether a direct colour pixel (DRGViewPlan A1) shows as black: no red,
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
// drgview.exe with no scene on its command line (DRGViewPlan G2d): it
// reads DRG_VIEW_SCENE, \GOOBER.DRG, which isn't on the card (the test's
// Goober is in \Scenes), and exits with DRG_VIEW_NOT_READ.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalDRGViewNoScene(STestKernal* psKernal)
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

	snprintf(szStartUp, sizeof(szStartUp), "%s %s\r\n", TEST_DRGVIEW_PATH, TEST_DRGVIEW_ARGUMENT);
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
	AssertInt(TEST_DRGVIEW_NOT_READ, sStatus.uiExitCode);
	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// DRGView on the HCP65 (DRGViewPlan.txt G5): drgview.exe on the DRGView
// machine reads the small Goober from the card (from \Scenes, as its
// command line says), makes his tables, bakes
// his walk and loads the coprocessors, then draws TEST_DRGVIEW_FRAMES
// frames of one pose and exits.  The screen shows him where the PC draws
// him (TestRaster65DrawGoober): the pixels that aren't black are the
// PC's, but for a few the W65C816's soft floats may move.  Each stage's
// cycles are printed with TEST_HCP65_TIMES, and TEST_HCP65_DRGVIEW_FRAME
// names a file for the screen.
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
	char					acConsole[512];
	size_t					uiConsole;
	const char*				szAt;
	char					szStartUp[96];
	CHCP65PS2Keyboard		cKeyboard;
	CHCP65PS2Mouse			cMouse;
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
	int32					iNode;
	FILE*					pFile;
	const char*				szProfile;
	uint32					uiUser;
	uint32					uiProcess;
	bool					bProfiled;
	STestKernalStatus		sStatus;
	uint8*					puiRAM;
	uint32*					puiFrame;
	uint32*					puiMenuFrame;
	bool					bMenuCaptured;
	uint32*					puiChooserFrame;
	bool					bChooserCaptured;
	uint64					auiChooserCycles[TEST_DRGVIEW_CHOOSER_VALUES];
	int						iBright;
	int						iChanged;
	uint16*					puiExpected;
	uint32					uiStatus;
	uint32					uiWidth;
	uint32					uiHeight;
	uint64					auiStageCycles[TEST_DRGVIEW_STAGES];
	uint64					auiFrameCycles[TEST_DRGVIEW_FRAMES];
	uint16					uiValue;
	bool					bMoved;
	int						iMismatches;
	bool					bCaptured;
	bool					bShown;
	bool					bExpected;
	int						iCovered;
	int						iDiffering;
	int						i;
	int						x;
	int						y;

	if (!TestKernalPutDRGViewFiles())
	{
		AssertTrue(false);
		return;
	}
	//The console is sent to the UART too ("console uart"), for its start-up lines (DRGViewPlan G4).  The scene is
	//named on the command line, quoted (G2d).
	snprintf(szStartUp, sizeof(szStartUp), "%s \"%s\" %s\r\nconsole uart\r\n", TEST_DRGVIEW_PATH, TEST_DRGVIEW_SCENE_PATH, TEST_DRGVIEW_ARGUMENT);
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
	AssertInt(4, pcCoprocessors->NumFitted());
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
	bProfiled = false;
	uiUser = 0;
	uiProcess = DEBUG_PROCESS_ANY;
	if (szProfile)
	{
		cDebug.Init();
		AssertTrue(cDebug.ReadFile(TEST_DRGVIEW_DEBUG));
		cMap.Init();
		AssertTrue(cMap.Read(TEST_DRGVIEW_MAP));
		cProfile.Init();
		cRecorder.Init(&cProfile, cMap.Text(), cDebug.GetLines(), ASM65_PROFILE_REGISTERS_W65C816);
		cTarget.Init(&cHCP65);
		cServerChannel.Init();
		cClientChannel.Init();
		AssertTrue(cServerChannel.Create("TestHCP65KernalDRGView"));
		AssertTrue(cClientChannel.Connect("TestHCP65KernalDRGView"));
		cServer.Init(&cServerChannel, &cTarget);
		cClient.Init(&cClientChannel);
		AssertTrue(cClient.Hello());
		AssertTrue(TestKernalDebugWait(&cServer, &cClient));
		AssertTrue(cClient.CanProfile());
		AssertTrue(cClient.FindBreakpointSpace("User", &uiUser));
		AssertTrue(cClient.Continue());
	}

	puiFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	puiMenuFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	bMenuCaptured = false;
	puiChooserFrame = (uint32*)malloc(640 * 480 * sizeof(uint32));
	bChooserCaptured = false;
	memset(auiChooserCycles, 0, sizeof(auiChooserCycles));
	memset(auiStageCycles, 0, sizeof(auiStageCycles));
	memset(auiFrameCycles, 0, sizeof(auiFrameCycles));
	bMoved = false;
	iMismatches = -1;
	bCaptured = false;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_DRGVIEW_MAX_RUNS; i++)
	{
		if (szProfile)
		{
			//Counted in the program's process, from its start.
			cServer.Tick(TEST_DRGVIEW_RUN_CYCLES);
			cClient.Poll(1);
			if (!bProfiled && cClient.IsStopped() && (cClient.GetStopReason() == DS_Process) && cClient.FindProcess(TEST_DRGVIEW_PATH, &uiProcess))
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
			cHCP65.Run(TEST_DRGVIEW_RUN_CYCLES);
		}
		if (!bMoved && cMouse.IsEnabled())
		{
			cMouse.Move(400, 300);
			bMoved = true;
		}

		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		uiValue = sStatus.uiUserValue;
		if ((uiValue >= TEST_DRGVIEW_STAGE_FIRST) && (uiValue < TEST_DRGVIEW_STAGE_FIRST + TEST_DRGVIEW_STAGES) && (auiStageCycles[uiValue - TEST_DRGVIEW_STAGE_FIRST] == 0))
		{
			auiStageCycles[uiValue - TEST_DRGVIEW_STAGE_FIRST] = cHCP65.NumCycles();
		}
		if ((uiValue >= TEST_DRGVIEW_STAGE_FRAME) && (uiValue < TEST_DRGVIEW_STAGE_FRAME + TEST_DRGVIEW_FRAMES) && (auiFrameCycles[uiValue - TEST_DRGVIEW_STAGE_FRAME] == 0))
		{
			auiFrameCycles[uiValue - TEST_DRGVIEW_STAGE_FRAME] = cHCP65.NumCycles();
		}
		if ((uiValue & 0xFF00) == TEST_DRGVIEW_REDRAW_CHECKED)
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
			TestKernalDRGViewWriteFrame(puiFrame, "TEST_HCP65_DRGVIEW_FRAME");
		}
		if ((uiValue >= TEST_DRGVIEW_CHOOSER_FIRST) && (uiValue < TEST_DRGVIEW_CHOOSER_FIRST + TEST_DRGVIEW_CHOOSER_VALUES) && (auiChooserCycles[uiValue - TEST_DRGVIEW_CHOOSER_FIRST] == 0))
		{
			auiChooserCycles[uiValue - TEST_DRGVIEW_CHOOSER_FIRST] = cHCP65.NumCycles();
		}

		//File > Open's chooser once it has painted (DRGViewPlan G2d-4), a second window over the first.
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

	if (sStatus.uiExitCode != 0)
	{
		//DRGView.cpp's DRG_VIEW_*, and what it put last: the stage it was in, or Raster65Host's error and result.
		printf("DRGView exited with %d, last putting $%04X\n", sStatus.uiExitCode, sStatus.uiUserValue);
	}
	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	AssertTrue(bCaptured);
	AssertTrue(bMenuCaptured);
	AssertTrue(bChooserCaptured);
	for (i = 0; i < TEST_DRGVIEW_CHOOSER_VALUES; i++)
	{
		AssertTrue(auiChooserCycles[i] != 0);
	}

	//The window paints partially (DRGViewPlan D-5); from the menu opening on, the program checked each partial paint
	//against drawing all of it, and none differed.
	AssertInt(0, iMismatches);
	if (getenv("TEST_HCP65_TIMES"))
	{
		//To the nearest run, TEST_DRGVIEW_RUN_CYCLES.
		printf("DRGView, cycles: to main %llu, reading the scene %llu, the mesh's tables %llu, baking %llu, the coprocessors %llu, the mesh to them %llu, the window and the first frame %llu, the second frame %llu\n",
			(unsigned long long)auiStageCycles[0], (unsigned long long)(auiStageCycles[1] - auiStageCycles[0]), (unsigned long long)(auiStageCycles[2] - auiStageCycles[1]),
			(unsigned long long)(auiStageCycles[3] - auiStageCycles[2]), (unsigned long long)(auiStageCycles[4] - auiStageCycles[3]),
			(unsigned long long)(auiStageCycles[5] - auiStageCycles[4]), (unsigned long long)(auiFrameCycles[0] - auiStageCycles[5]),
			(unsigned long long)(auiFrameCycles[1] - auiFrameCycles[0]));
		printf("DRGView, cycles: the third frame %llu (the View menu opened before it), the fourth %llu, the fifth %llu (with the partial paints checked)\n", (unsigned long long)(auiFrameCycles[2] - auiFrameCycles[1]), (unsigned long long)(auiFrameCycles[3] - auiFrameCycles[2]), (unsigned long long)(auiFrameCycles[4] - auiFrameCycles[3]));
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
		AssertTrue(cProfile.WriteReport(szProfile, TEST_DRGVIEW_PROFILE_MOST));
		szTree.Init(szProfile)->Append(".tree");
		pFile = fopen(szTree.Text(), "w");
		if (pFile)
		{
			fprintf(pFile, "%llu cycles\n", (unsigned long long)cProfile.NumCycles());
			TestKernalWriteProfileTree(pFile, &cProfile, ASM_TREE_ROOT, -1, cProfile.NumCycles() / TEST_DRGVIEW_PROFILE_PART);
			fclose(pFile);
		}
		szTree.Kill();
		iNode = TestKernalDRGViewFindNode(&cProfile, ASM_TREE_ROOT, TEST_DRGVIEW_PROFILE_CHOOSER);
		AssertTrue(iNode >= 0);
		if (iNode >= 0)
		{
			szTree.Init(szProfile)->Append(".chooser");
			pFile = fopen(szTree.Text(), "w");
			if (pFile)
			{
				TestKernalWriteProfileTree(pFile, &cProfile, (uint32)iNode, 0, cProfile.GetTreeNode((uint32)iNode)->ulliCycles / TEST_DRGVIEW_CHOOSER_PART);
				fclose(pFile);
			}
			szTree.Kill();
		}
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

	//The PC's frame, and which of its pixels show: the screen's are the same but for a few.
	if (bCaptured)
	{
		puiExpected = (uint16*)malloc(RASTER65_WIDTH * RASTER65_HEIGHT * sizeof(uint16));
		AssertTrue(TestRaster65DrawGoober(0.0f, TEST_DRGVIEW_POSE_WALK, TEST_DRGVIEW_ANGLE, puiExpected));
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
		printf("DRGView: %d pixels shown on the PC, %d different on the machine\n", iCovered, iDiffering);
		AssertTrue(iCovered > 5000);
		AssertTrue(iDiffering * 50 < iCovered);
		free(puiExpected);

		//The menu bar's File and View, and the status line's file name, drawn over the frame.
		iBright = TestKernalDRGViewCount(puiFrame, NULL, 0, 0, RASTER65_WIDTH, TEST_DRGVIEW_BAR_BOTTOM, &iChanged);
		printf("DRGView: %d bright pixels in the menu bar,", iBright);
		AssertTrue(iBright > 20);
		iBright = TestKernalDRGViewCount(puiFrame, NULL, 0, TEST_DRGVIEW_STATUS_TOP, TEST_DRGVIEW_POINTER_X, RASTER65_HEIGHT, &iChanged);
		printf(" %d in the status line", iBright);
		AssertTrue(iBright > 20);

		//The View menu, opened over the frame: its Pause is drawn where the view was.
		if (bMenuCaptured)
		{
			iBright = TestKernalDRGViewCount(puiMenuFrame, puiFrame, TEST_DRGVIEW_MENU_LEFT, TEST_DRGVIEW_BAR_BOTTOM, TEST_DRGVIEW_MENU_RIGHT, TEST_DRGVIEW_MENU_BOTTOM, &iChanged);
			printf(", and the menu %d bright, %d changed", iBright, iChanged);
			AssertTrue(iBright > 10);
			AssertTrue(iChanged > 100);
		}
		printf("\n");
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
	if (getenv("TEST_HCP65_TIMES"))
	{
		printf("DRGView, cycles: the chooser made and painted %llu, its next tick and closing %llu\n", (unsigned long long)(auiChooserCycles[1] - auiChooserCycles[0]), (unsigned long long)(auiChooserCycles[2] - auiChooserCycles[1]));
	}

	//The start-up's lines, in order, on the console (DRGViewPlan G4).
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
	szAt = strstr(acConsole, "Reading the scene");
	AssertNotNull(szAt);
	szAt = szAt ? strstr(szAt, "Making the mesh's tables") : NULL;
	AssertNotNull(szAt);
	szAt = szAt ? strstr(szAt, "Baking the walk's poses") : NULL;
	AssertNotNull(szAt);
	szAt = szAt ? strstr(szAt, "Loading the coprocessors") : NULL;
	AssertNotNull(szAt);
	szAt = szAt ? strstr(szAt, "Giving them the mesh") : NULL;
	AssertNotNull(szAt);
	szAt = szAt ? strstr(szAt, "Making the window") : NULL;
	AssertNotNull(szAt);
	cPrinter.Kill();
	if (pfConsole)
	{
		fclose(pfConsole);
	}

	free(puiChooserFrame);
	free(puiMenuFrame);
	free(puiFrame);
	cMouse.Kill();
	cKeyboard.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();

	TestKernalDRGViewNoScene(psKernal);
}

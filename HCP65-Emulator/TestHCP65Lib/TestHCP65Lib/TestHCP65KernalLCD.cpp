#include <stdlib.h>
#include <string.h>
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65LCD.h"
#include "HCP65Lib/HCP65Video.h"
#include "TestLib/Assert.h"
#include "TestHCP65Kernal.h"


//////////////////////////////////////////////////////////////////////////
//
// The first line of the LCD, its 16 characters, into szLine; the column
// its "HCP65" starts at, -1 if it isn't on it once among spaces.
//
//////////////////////////////////////////////////////////////////////////
static int TestLCDLine(CHCP65LCDBoard* pcLCD, char* szLine)
{
	int		i;
	int		iColumn;
	char*	szFound;

	for (i = 0; i < HCP65_LCD_COLUMNS; i++)
	{
		szLine[i] = (char)pcLCD->GetDDRAM((uint8)i);
	}
	szLine[HCP65_LCD_COLUMNS] = '\0';
	szFound = strstr(szLine, "HCP65");
	if (!szFound)
	{
		return -1;
	}
	iColumn = (int)(szFound - szLine);
	for (i = 0; i < HCP65_LCD_COLUMNS; i++)
	{
		if (((i < iColumn) || (i >= iColumn + 5)) && (szLine[i] != ' '))
		{
			return -1;
		}
	}
	return iColumn;
}


//////////////////////////////////////////////////////////////////////////
//
// The console's machine with an LCD and SNES Board (Machines/LCD.xml).
// Its driver is loaded from \OS\Drivers\LCD.DRV and sets the display up:
// on, two lines, blank.  lcdtest (\LCDTEST.EXE, LCDTest.cpp) bounces
// HCP65 along the first line, a character at a time, from column 0 to 11
// and back (a line is looked at as it is being written now and then: it is
// skipped); a key ends it and the display is cleared.  The driver never
// gives the display anything while it is busy.  sprites' Maki is walked
// by the first SNES controller, and the stage's flower is in front of
// her.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalLCD(STestKernal* psKernal)
{
	STestConsole		sConsole;
	STestKernalStatus	sStatus;
	CHCP65SDCard*		pcSDCard;
	CHCP65LCDBoard*		pcLCD;
	SHCP65LCDPicture	sPicture;
	CChars				szScreen;
	char				szLine[HCP65_LCD_COLUMNS + 1];
	int					iColumn;
	int					iLast;
	int					iMax;
	int					iTorn;
	bool				bBack;
	uint8*				puiStage;
	int					iStart;
	int					iMoved;
	int					iRight;
	int					iShown;
	int					iPixels;
	int					i;

	AssertTrue(TestConsoleReadFont(sConsole.auiFont));
	if (!TestKernalPutSystemFiles())
	{
		return;
	}
	sConsole.uiStatus = TEST_KERNAL_STATUS_ADDRESS;
	sConsole.puiFrame = (uint32*)malloc(1024 * 768 * sizeof(uint32));

	sConsole.cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&sConsole.cMainboard, &sConsole.cHCP65, TEST_HCP65_LCD_MACHINE))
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
	pcLCD = (CHCP65LCDBoard*)TestKernalBoard(&sConsole.cMainboard, TEST_HCP65_LCD_SOCKET, HCP65_LCD_BOARD_NAME);
	sConsole.cKeyboard.Init();
	sConsole.cKeyboard.Attach(sConsole.pcPS2->GetPort(0));
	sConsole.pcPS2->GetPort(1)->SetPlugged(false);
	TestKernalStart(&sConsole.cHCP65, psKernal);

	//The driver is loaded and has set the display up: on and blank.
	szScreen.Init();
	AssertTrue(TestConsoleRunUntil(&sConsole, TEST_HCP65_SHELL_BANNER "\n/ $\n", &szScreen));
	TestKernalReadStatus(sConsole.cHCP65.GetMPURAM(), sConsole.uiStatus, &sStatus);
	AssertInt((1 << TEST_HCP65_VIDEO_SOCKET) | (1 << TEST_HCP65_PS2_SOCKET) | (1 << TEST_HCP65_LCD_SOCKET), sStatus.uiLoadedDrivers);
	pcLCD->GetPicture(&sPicture, sConsole.cHCP65.NumCycles());
	AssertTrue(sPicture.bOn);
	AssertInt(-1, TestLCDLine(pcLCD, szLine));
	AssertString("                ", szLine);

	//lcdtest: HCP65 goes right a column at a time to 11, then back.
	TestConsoleType(&sConsole, "lcdtest\r");
	iLast = -1;
	iMax = -1;
	iTorn = 0;
	bBack = false;
	for (i = 0; (i < 4000) && !bBack; i++)
	{
		sConsole.cHCP65.Run(TEST_UART_RUN_CYCLES);
		iColumn = TestLCDLine(pcLCD, szLine);
		if (iLast == -1)
		{
			if (iColumn != -1)
			{
				AssertInt(0, iColumn);
				iLast = iColumn;
			}
			continue;
		}
		if (iColumn == -1)
		{
			//The line is being written, a character at a time.
			iTorn++;
			continue;
		}
		AssertTrue(iColumn <= HCP65_LCD_COLUMNS - 5);
		AssertTrue((iColumn == iLast) || (iColumn == iLast + 1) || (iColumn == iLast - 1));
		if (iColumn > iMax)
		{
			iMax = iColumn;
		}
		if (iColumn < iLast)
		{
			AssertInt(HCP65_LCD_COLUMNS - 5, iMax);
			bBack = true;
		}
		iLast = iColumn;
	}
	AssertTrue(bBack);
	AssertInt(10, iLast);
	AssertTrue(iTorn < 10);

	//A key ends it, and the display is blank again.
	TestConsoleType(&sConsole, " ");
	AssertTrue(TestConsoleRunUntil(&sConsole, "/ $\n", &szScreen));
	AssertInt(-1, TestLCDLine(pcLCD, szLine));
	AssertString("                ", szLine);
	AssertLong(0, (int64)pcLCD->NumIgnored());

	//sprites: the first controller walks Maki right while Right is held, then left while Left is, and she stands
	//still when nothing is.  Without a Blitter Board a frame takes the processor longer than one of the screen's, so
	//she steps about every third: 0.6s of a direction is about 25 pixels.
	puiStage = TestSpritesReadStage();
	AssertTrue(puiStage != NULL);
	TestConsoleSprites(&sConsole, puiStage, false);
	AssertTrue(TestSpritesFrame(&sConsole, puiStage, &iStart, &iRight));
	pcLCD->SetButtons(0, HCP65_SNES_RIGHT);
	for (i = 0; i < 60; i++)
	{
		sConsole.cHCP65.Run(TEST_UART_RUN_CYCLES);
	}
	AssertTrue(TestSpritesFrame(&sConsole, puiStage, &iMoved, &iRight));
	AssertTrue(iMoved > iStart + 20);
	pcLCD->SetButtons(0, 0);
	for (i = 0; i < 30; i++)
	{
		sConsole.cHCP65.Run(TEST_UART_RUN_CYCLES);
	}
	AssertTrue(TestSpritesFrame(&sConsole, puiStage, &iStart, &iRight));
	for (i = 0; i < 20; i++)
	{
		sConsole.cHCP65.Run(TEST_UART_RUN_CYCLES);
	}
	AssertTrue(TestSpritesFrame(&sConsole, puiStage, &iMoved, &iRight));
	AssertInt(iStart, iMoved);
	pcLCD->SetButtons(0, HCP65_SNES_LEFT);
	for (i = 0; i < 20; i++)
	{
		sConsole.cHCP65.Run(TEST_UART_RUN_CYCLES);
	}
	AssertTrue(TestSpritesFrame(&sConsole, puiStage, &iStart, &iRight));	//Facing left now: her frames are the other way round.
	for (i = 0; i < 60; i++)
	{
		sConsole.cHCP65.Run(TEST_UART_RUN_CYCLES);
	}
	AssertTrue(TestSpritesFrame(&sConsole, puiStage, &iMoved, &iRight));
	AssertTrue(iMoved < iStart - 20);

	//At the right of the stage she is across the flower, which is in front of her: all of its pixels are the stage's.
	pcLCD->SetButtons(0, HCP65_SNES_RIGHT);
	for (i = 0; i < 400; i++)
	{
		sConsole.cHCP65.Run(TEST_UART_RUN_CYCLES);
	}
	pcLCD->SetButtons(0, 0);
	for (i = 0; i < 30; i++)
	{
		sConsole.cHCP65.Run(TEST_UART_RUN_CYCLES);
	}
	AssertTrue(TestSpritesFrame(&sConsole, puiStage, &iMoved, &iRight));
	AssertTrue(iMoved > TEST_SPRITES_FLOWER_X - TEST_SPRITES_MAKI_WIDTH);
	iShown = TestSpritesFlowerShown(sConsole.puiFrame, puiStage, &iPixels);
	AssertTrue(iPixels > 1000);
	AssertInt(iPixels, iShown);
	pcLCD->SetButtons(0, 0);
	free(puiStage);
	TestConsoleType(&sConsole, "\x1B");
	AssertTrue(TestConsoleRunUntil(&sConsole, "/ $\n", &szScreen));

	AssertFalse(sConsole.cHCP65.IsStopped());
	szScreen.Kill();
	sConsole.cKeyboard.Kill();
	free(sConsole.puiFrame);
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	sConsole.cHCP65.Kill();
	sConsole.cMainboard.Kill();
}

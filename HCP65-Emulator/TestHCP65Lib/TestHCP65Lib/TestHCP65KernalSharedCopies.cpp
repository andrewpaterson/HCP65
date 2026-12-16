#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BaseLib/FatImageFile.h"
#include "HCP65Lib/HCP65.h"
#include "HCP65Lib/HCP65Machine.h"
#include "HCP65Lib/HCP65Blitter.h"
#include "HCP65Lib/HCP65Graphics.h"
#include "HCP65Lib/HCP65Video.h"
#include "HCP65Lib/HCP65UART.h"
#include "TestLib/Assert.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"
#include "TestHCP65KernalCopies.h"
#include "Programs/SharedCopies/SharedCopies.h"


#define TEST_SHARED_CARD_IMAGE		TestKernalOutput("SharedCopiesCard.img")
#define TEST_SHARED_PROGRAM			"Programs" _FS_ "SharedCopies" _FS_ "SharedCopies.vcxproj"
#define TEST_SHARED_PATH			"\\shared.exe"
#define TEST_SHARED_STARTUP			TEST_SHARED_PATH "\r\nconsole uart\r\n"
#define TEST_SHARED_LOSE_STARTUP	TEST_SHARED_PATH " 3\r\nconsole uart\r\n"	//SHARED_LOSE.
#define TEST_SHARED_NONE_MACHINE	TEST_HCP65_MACHINES _FS_ "SharedCopiesNone.xml"
#define TEST_SHARED_MACHINE			TEST_HCP65_MACHINES _FS_ "SharedCopies.xml"
#define TEST_SHARED_BURST_MACHINE	TEST_HCP65_MACHINES _FS_ "SharedCopiesBurst.xml"
#define TEST_SHARED_ONE_MACHINE		TEST_HCP65_MACHINES _FS_ "SharedCopiesOne.xml"
#define TEST_SHARED_RUNS			12000		//Of TEST_UART_RUN_CYCLES: two minutes.
#define TEST_SHARED_LOOK_CYCLES		25000		//Between two looks: a millisecond, and the program gives the test SHARED_LOOK_TICKS.
#define TEST_SHARED_TICK_CYCLES		(TEST_UART_CLOCK_RATE / 256)

#define TEST_SHARED_VIDEO_SOCKET	17
#define TEST_SHARED_BOARD_SOCKET	17			//A satellite's Blitter or Graphics Board.
#define TEST_SHARED_CHIPS			4
#define TEST_SHARED_CHIP_SIZE		(SHARED_WIDTH * SHARED_HEIGHT)
#define TEST_SHARED_STAGE_SIZE		(TEST_SHARED_CHIPS * TEST_SHARED_CHIP_SIZE)

//What happens to MPU1.
#define TEST_SHARED_RUNS_ON			0
#define TEST_SHARED_DEAF			1			//Its NMI handler looks for no more jobs once the first picture is drawn.
#define TEST_SHARED_LOST			2			//It is sent bytes, then stops in the middle of a copy (SHARED_LOSE).


//shared.exe's pictures, for TestKernalRunFull: what it draws with MPU0's program on the first machine is kept, and every
//other time it draws a stage, whichever processor it is on and whichever boards there are, the Video Board's memory must
//be the same.  Each processor's ticks are counted too: none is lost to a satellite's copies.
class CTestKernalSharedCopies : public CTestKernalFullWatch
{
protected:
	uint8*				mpuiPictures;			//A stage's after another, each the picture's part of the four chips.
	uint32				muiTicksAddress;
	CHCP65VideoBoard*	mpcVideo;
	CHCP65*				mapcHCP65[HCP65_MAINBOARD_MAX_PROCESSORS];
	CHCP65BlitterBoard*	mapcBoards[HCP65_MAINBOARD_MAX_PROCESSORS];
	uint64				mauiCopied[HCP65_MAINBOARD_MAX_PROCESSORS];
	uint16				mauiValues[HCP65_MAINBOARD_MAX_PROCESSORS];		//The last each processor's program put.
	uint16				mauiStages[HCP65_MAINBOARD_MAX_PROCESSORS];		//Looked at.
	uint32				mauiStartTicks[HCP65_MAINBOARD_MAX_PROCESSORS];
	uint64				muiStartCycles;			//0 until the first stage is drawn.
	uint32				mauiTicks[HCP65_MAINBOARD_MAX_PROCESSORS];		//Since then.
	uint64				muiCycles;
	bool				mbKeep;
	bool				mbKept;
	int					miLoss;					//TEST_SHARED_*.
	bool				mbStop;					//MPU1 is to stop when its board is next in a copy,
	bool				mbStopped;				//and has.
	uint32				muiNmiCopies;

public:
	void	Init(STestKernal* psKernal);
	void	SetLoss(int iLoss);
	bool	IsLost(void);
	void	Kill(void);

	void	Attach(CHCP65Mainboard* pcMainboard, CHCP65* pacHCP65) override;
	void	Run(CHCP65Machine* pcMachine, uint64 uiCycles) override;

	uint64	NumCopied(int iProcessor);
	uint16	NumStages(int iProcessor);
	void	CheckTicks(void);

protected:
	uint32	Ticks(int iProcessor);
	void	Tell(uint16 uiValue);
	void	Stop(CHCP65Machine* pcMachine);
	void	Look(int iProcessor, uint16 uiStage);
};


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalSharedCopies::Init(STestKernal* psKernal)
{
	mpuiPictures = (uint8*)malloc((size_t)SHARED_NUM_STAGES * TEST_SHARED_STAGE_SIZE);
	mbKept = false;
	miLoss = TEST_SHARED_RUNS_ON;
	muiTicksAddress = psKernal->uiTicks;
	muiNmiCopies = psKernal->uiNmiCopies;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalSharedCopies::Kill(void)
{
	free(mpuiPictures);
}


//////////////////////////////////////////////////////////////////////////
//
// A machine that is starting: the first is the one whose pictures are
// kept.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalSharedCopies::Attach(CHCP65Mainboard* pcMainboard, CHCP65* pacHCP65)
{
	const char*	szType;
	int			iSocket;
	int			i;

	mbKeep = !mbKept;
	mbKept = true;
	mbStop = false;
	mbStopped = false;
	muiStartCycles = 0;
	muiCycles = 0;
	mpcVideo = (CHCP65VideoBoard*)pcMainboard->GetBoard(TEST_SHARED_VIDEO_SOCKET, 0);
	AssertString(HCP65_VIDEO_BOARD_NAME, pcMainboard->GetBoardType(TEST_SHARED_VIDEO_SOCKET, 0));
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		mapcHCP65[i] = &pacHCP65[i];
		mauiValues[i] = 0;
		mauiStages[i] = 0;
		mauiCopied[i] = 0;
		iSocket = (i == 0) ? TEST_HCP65_GRAPHICS_SOCKET : TEST_SHARED_BOARD_SOCKET;
		szType = pcMainboard->GetBoardType(iSocket, i);
		mapcBoards[i] = NULL;
		if (szType && ((strcmp(szType, HCP65_BLITTER_NAME) == 0) || (strcmp(szType, HCP65_GRAPHICS_NAME) == 0)))
		{
			mapcBoards[i] = (CHCP65BlitterBoard*)pcMainboard->GetBoard(iSocket, i);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalSharedCopies::Run(CHCP65Machine* pcMachine, uint64 uiCycles)
{
	uint64	uiEnd;
	uint16	uiValue;
	int		i;

	uiEnd = pcMachine->NumCycles() + uiCycles;
	while ((pcMachine->NumCycles() < uiEnd) && !mapcHCP65[0]->IsStopped())
	{
		if (mbStop)
		{
			Stop(pcMachine);
		}
		pcMachine->Run(TEST_SHARED_LOOK_CYCLES);
		for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
		{
			uiValue = TestKernalCopiesUserValue(mapcHCP65[i]);
			if (uiValue == mauiValues[i])
			{
				continue;
			}
			mauiValues[i] = uiValue;
			if ((uiValue >= SHARED_DRAWN) && (uiValue < SHARED_DRAWN + SHARED_NUM_STAGES))
			{
				Look(i, (uint16)(uiValue - SHARED_DRAWN));
			}
			else if (i == 0)
			{
				Tell(uiValue);
			}
		}
		if (muiStartCycles != 0)
		{
			muiCycles = pcMachine->NumCycles() - muiStartCycles;
		}
		for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
		{
			mauiTicks[i] = Ticks(i) - mauiStartTicks[i];
			mauiCopied[i] = mapcBoards[i] ? mapcBoards[i]->NumBytesCopied() : 0;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// SHARED_LOSE's program says it is ready: for MPU1's port to be sent its
// bytes, or for MPU1 to be stopped.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalSharedCopies::Tell(uint16 uiValue)
{
	uint8*				puiBytes;
	CHCP65UARTBoard*	pcUART;
	int					i;

	if (uiValue == SHARED_SEND)
	{
		pcUART = (CHCP65UARTBoard*)mapcHCP65[1]->GetDevice(TEST_HCP65_FULL_UART_SOCKET);
		puiBytes = (uint8*)malloc(SHARED_RECEIVED);
		for (i = 0; i < SHARED_RECEIVED; i++)
		{
			puiBytes[i] = SHARED_BYTE((uint16)i);
		}
		pcUART->GetTTL()->HostSend(puiBytes, SHARED_RECEIVED);
		free(puiBytes);
	}
	else if (uiValue == SHARED_STOP)
	{
		mbStop = true;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Runs until MPU1's board is in a copy, for up to a tenth of a second,
// and holds MPU1 in reset there, which stops the board.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalSharedCopies::Stop(CHCP65Machine* pcMachine)
{
	int	i;

	for (i = 0; (i < TEST_UART_CLOCK_RATE / 10 / HCP65_MACHINE_BURST) && !mapcBoards[1]->IsCopying(); i++)
	{
		pcMachine->Run(HCP65_MACHINE_BURST);
	}
	if (mapcBoards[1]->IsCopying())
	{
		mapcHCP65[1]->SetHeldInReset(true);
		mbStop = false;
		mbStopped = true;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Stage uiStage is drawn by a program on processor iProcessor.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalSharedCopies::Look(int iProcessor, uint16 uiStage)
{
	uint8*	puiKept;
	uint8*	puiChip;
	int		iChip;
	int		i;

	if (muiStartCycles == 0)
	{
		muiStartCycles = mapcHCP65[0]->NumCycles();
		for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
		{
			mauiStartTicks[i] = Ticks(i);
		}
		if (miLoss == TEST_SHARED_DEAF)
		{
			mapcHCP65[1]->GetMPURAM()[muiNmiCopies] = 0;
		}
	}
	mauiStages[iProcessor]++;
	for (iChip = 0; iChip < TEST_SHARED_CHIPS; iChip++)
	{
		puiKept = &mpuiPictures[(size_t)uiStage * TEST_SHARED_STAGE_SIZE + iChip * TEST_SHARED_CHIP_SIZE];
		puiChip = mpcVideo->GetChip(iChip / 2, iChip % 2);
		if (mbKeep && (iProcessor == 0))
		{
			memcpy(puiKept, puiChip, TEST_SHARED_CHIP_SIZE);
			continue;
		}
		for (i = 0; (i < TEST_SHARED_CHIP_SIZE) && (puiKept[i] == puiChip[i]); i++)
		{
		}
		if (i < TEST_SHARED_CHIP_SIZE)
		{
			printf("MPU%d, stage %d, chip %d: %02X at (%d, %d), not %02X\n", iProcessor, (int)uiStage, iChip, puiChip[i], i % SHARED_WIDTH, i / SHARED_WIDTH, puiKept[i]);
			fflush(stdout);
		}
		AssertInt(TEST_SHARED_CHIP_SIZE, i);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Processor iProcessor's guiKernalTicks.
//
//////////////////////////////////////////////////////////////////////////
uint32 CTestKernalSharedCopies::Ticks(int iProcessor)
{
	uint8*	puiTicks;

	puiTicks = &mapcHCP65[iProcessor]->GetMPURAM()[muiTicksAddress];
	return (uint32)puiTicks[0] | ((uint32)puiTicks[1] << 8) | ((uint32)puiTicks[2] << 16) | ((uint32)puiTicks[3] << 24);
}


//////////////////////////////////////////////////////////////////////////
//
// Every processor counted the ticks there were, to one at either end.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalSharedCopies::CheckTicks(void)
{
	int64	iTicks;
	int		i;

	iTicks = (int64)(muiCycles / TEST_SHARED_TICK_CYCLES);
	AssertTrue(iTicks > 256);
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		if ((i == 1) && mbStopped)
		{
			continue;
		}
		if (((int64)mauiTicks[i] < iTicks - 2) || ((int64)mauiTicks[i] > iTicks + 2))
		{
			printf("MPU%d: %u ticks of %d\n", i, mauiTicks[i], (int)iTicks);
			fflush(stdout);
			AssertTrue(false);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint64 CTestKernalSharedCopies::NumCopied(int iProcessor) { return mauiCopied[iProcessor]; }
uint16 CTestKernalSharedCopies::NumStages(int iProcessor) { return mauiStages[iProcessor]; }
void CTestKernalSharedCopies::SetLoss(int iLoss) { miLoss = iLoss; }
bool CTestKernalSharedCopies::IsLost(void) { return mbStopped; }


//////////////////////////////////////////////////////////////////////////
//
// shared.exe on szMachine: its exit code is 0, every stage was the same
// on each processor that isn't lost, the boards in uiBoards (bit n for
// MPUn's) copied and no ticks were lost.  iLoss is TEST_SHARED_*.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalSharedRun(STestKernal* psKernal, CTestKernalSharedCopies* pcCopies, const char* szMachine, uint8 uiBoards, int iLoss)
{
	FILE*	pfConsole;
	int		i;

	pfConsole = tmpfile();
	AssertNotNull(pfConsole);
	if (!pfConsole)
	{
		return;
	}
	pcCopies->SetLoss(iLoss);
	AssertInt(0, TestKernalRunFull(psKernal, szMachine, pfConsole, TEST_SHARED_RUNS, pcCopies));
	AssertBool(iLoss == TEST_SHARED_LOST, pcCopies->IsLost());
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		AssertInt(((iLoss == TEST_SHARED_LOST) && (i == 1)) ? 0 : SHARED_NUM_STAGES, pcCopies->NumStages(i));
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("%s MPU%d copied %llu\n", szMachine, i, (unsigned long long)pcCopies->NumCopied(i));
		}
		//The pictures alone are more than this.
		AssertBool((uiBoards & (1 << i)) != 0, pcCopies->NumCopied(i) > TEST_SHARED_CHIP_SIZE);
	}
	pcCopies->CheckTicks();
	fclose(pfConsole);
}


//////////////////////////////////////////////////////////////////////////
//
// Every processor's Blitter and Graphics Boards as one pool
// (Kernal/BlitterSharingPlan.txt part A): the same program on each
// processor of Mainboard Full draws the same pictures, and has the same
// bytes copied, with a board on each processor, with one on MPU1 alone
// and with MPU0's alone, and every board there is takes part.  A program
// on each satellite works all the while, and its answers are right.
//
// Then MPU1 stops copying (A7).  With its handler looking for no jobs the
// ones it has are taken back, the pictures are still right and its
// programs go on.  And with MPU1 stopped in the middle of a copy
// (SHARED_LOSE, which first has its UART Board receive at 115,200 baud
// through the copies) it is left out and its programs are over.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalSharedCopies(STestKernal* psKernal)
{
	CTestKernalSharedCopies	cCopies;

	if (!TestKernalPutCoprocessorFiles(TEST_SHARED_CARD_IMAGE, TEST_SHARED_PATH, TEST_SHARED_PROGRAM, NULL, NULL, NULL, TEST_HCP65_UART_DRIVER, TEST_HCP65_UART_DRIVER_PATH) ||
		!TestKernalPutDriver(TEST_SHARED_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!TestKernalPutDriver(TEST_SHARED_CARD_IMAGE, TEST_HCP65_BLITTER_DRIVER_PATH, TEST_HCP65_BLITTER_DRIVER) ||
		!TestKernalPutDriver(TEST_SHARED_CARD_IMAGE, TEST_HCP65_GRAPHICS_DRIVER_PATH, TEST_HCP65_GRAPHICS_DRIVER) ||
		!FatPutFileOnImage(TEST_SHARED_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)TEST_SHARED_STARTUP, strlen(TEST_SHARED_STARTUP)))
	{
		AssertTrue(false);
		return;
	}
	cCopies.Init(psKernal);
	TestKernalSharedRun(psKernal, &cCopies, TEST_SHARED_NONE_MACHINE, 0x01, TEST_SHARED_RUNS_ON);
	TestKernalSharedRun(psKernal, &cCopies, TEST_SHARED_MACHINE, 0x07, TEST_SHARED_RUNS_ON);
	TestKernalSharedRun(psKernal, &cCopies, TEST_SHARED_ONE_MACHINE, 0x02, TEST_SHARED_RUNS_ON);
	TestKernalSharedRun(psKernal, &cCopies, TEST_SHARED_BURST_MACHINE, 0x05, TEST_SHARED_DEAF);
	AssertTrue(FatPutFileOnImage(TEST_SHARED_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)TEST_SHARED_LOSE_STARTUP, strlen(TEST_SHARED_LOSE_STARTUP)));
	TestKernalSharedRun(psKernal, &cCopies, TEST_SHARED_BURST_MACHINE, 0x07, TEST_SHARED_LOST);
	cCopies.Kill();
}

#include <stdio.h>
#include <string.h>
#include "BaseLib/FatImageFile.h"
#include "TestLib/Assert.h"
#include "HCP65Lib/HCP65Machine.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65UART.h"
#include "HCP65Lib/HCP65UARTPrinter.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"


#define TEST_HCP65_FULL_CARD_IMAGE	TestKernalOutput("FullCard.img")
#define TEST_HCP65_FULL_STARTUP		TEST_HCP65_PRINT_PATH " 7\r\nconsole uart\r\n"
#define TEST_HCP65_FULL_PRINTED		"Board 0:3 SD Card Board"	//print.exe 7's first line: the boards, MPU0's first.
#define TEST_HCP65_FULL_MPU1_RAN	"MPU1 start 0 as 1:255, wait 5, exit 8\n"	//print.exe 8 on MPU1 (C1): started, its ID 1:$FF,
#define TEST_HCP65_FULL_MPU2_RAN	"MPU2 start 0 as 2:255, wait 5, exit 8\n"	//it exited with 8, having read its size through MPU0.
#define TEST_HCP65_FULL_MPU1_NONE	"MPU1 start 18 as 0:0\n"	//KERNAL_RESULT_NO_PROCESSOR: it isn't up.
#define TEST_HCP65_FULL_MPU2_NONE	"MPU2 start 18 as 0:0\n"
#define TEST_HCP65_FULL_MPU1_UART	"Board 1:16 UART Board, 2 units, UART.DRV\n"	//MPU1's, its driver loaded by MPU1 (C5).
#define TEST_KERNAL_SATELLITE_UART	0x0001		//uiSatelliteDrivers: MPU1's socket 16.

//MPU0's check of the messages (Kernal/KernalProcessors.h's KERNAL_MESSAGES_*).
#define TEST_KERNAL_MESSAGES_PONG		0x0001		//<< n: MPUn answered a ping.
#define TEST_KERNAL_MESSAGES_RELAYED	0x0008		//MPU1 and MPU2 pinged each other through MPU0.
#define TEST_KERNAL_MESSAGES_WROTE		0x0010		//<< n: MPUn wrote main memory throughout MPU0's DMA.
#define TEST_KERNAL_MESSAGES_CALLED		0x0100		//<< n: MPUn's forwarded file calls found what MPU0 finds.
#define TEST_KERNAL_MESSAGES_HEAP		0x1000		//<< n: MPUn's main memory heap, from its pool, worked and refilled (C9).
#define TEST_KERNAL_POOL_BANKS			10			//A satellite's pool after its check: 4 for its first allocation, 6 more for
													//its 4 bank one (Kernal/KernalMemory.h's KERNAL_POOL_BANKS).


//A Mainboard Full machine as the emulator app makes it (HCP65Emulator's SetUpMachine): a processor for each Processor
//Board fitted, each with the boot loader's ROM, sharing main memory.
struct STestFull
{
	CHCP65Machine		cMachine;
	CHCP65				acHCP65[HCP65_MAINBOARD_MAX_PROCESSORS];
	CTestMainboard		cMainboard;
	bool				abMade[HCP65_MAINBOARD_MAX_PROCESSORS];
	STestKernalStatus	asStatus[HCP65_MAINBOARD_MAX_PROCESSORS];
	bool				abContention[HCP65_MAINBOARD_MAX_PROCESSORS];
};


//////////////////////////////////////////////////////////////////////////
//
// Boots szMachine (Full.xml or FullTwo.xml) with the Full card until
// MPU0's start up program has exited, its console's text (MPU0's UART
// Board's TTL port) going to pfFile.  Each processor's status is read
// into psFull->asStatus at the end, and whether it saw Contention; a
// processor not fitted is left out of the machine, and so is one held
// (bit n of uiHeld for MPUn): fitted, but never run.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalBootFull(STestKernal* psKernal, STestFull* psFull, const char* szMachine, FILE* pfFile, uint8 uiHeld)
{
	CHCP65SDCard*		pcSDCard;
	CHCP65UARTBoard*	pcUART;
	CHCP65UARTPrinter	cPrinter;
	int					i;

	memset(psFull->asStatus, 0, sizeof(psFull->asStatus));
	psFull->cMachine.Init();
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		psFull->abMade[i] = false;
	}
	psFull->acHCP65[0].Init(TEST_UART_CLOCK_RATE);
	psFull->abMade[0] = true;
	if (!TestKernalPlugIn(&psFull->cMainboard, &psFull->acHCP65[0], szMachine))
	{
		psFull->acHCP65[0].Kill();
		psFull->cMainboard.Kill();
		psFull->cMachine.Kill();
		return;
	}
	AssertInt(HMB_Full, psFull->cMainboard.GetType());
	psFull->cMachine.SetBurst(psFull->cMainboard.GetBurst());
	AssertTrue(psFull->cMachine.AddProcessor(&psFull->acHCP65[0]));
	for (i = 1; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		if (psFull->cMainboard.IsFitted(i))
		{
			psFull->acHCP65[i].Init(TEST_UART_CLOCK_RATE);
			psFull->abMade[i] = true;
			AssertTrue(psFull->cMainboard.PlugIn(&psFull->acHCP65[i], i));
			if (!(uiHeld & (1 << i)))
			{
				AssertTrue(psFull->cMachine.AddProcessor(&psFull->acHCP65[i]));
			}
		}
	}

	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&psFull->cMainboard, TEST_HCP65_LARGE_SD_SOCKET, HCP65_SD_NAME);
	pcUART = (CHCP65UARTBoard*)TestKernalBoard(&psFull->cMainboard, TEST_HCP65_LARGE_UART_SOCKET, HCP65_UART_NAME);
	cPrinter.Init(pfFile);
	cPrinter.Attach(pcUART->GetTTL());
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		if (psFull->abMade[i] && !(uiHeld & (1 << i)))
		{
			TestKernalStart(&psFull->acHCP65[i], psKernal);
			psFull->acHCP65[i].GetDebugPort()->Watch(false);
		}
	}
	psFull->cMachine.Reset();

	for (i = 0; i < TEST_HCP65_MAX_RUNS; i++)
	{
		psFull->cMachine.Run(TEST_UART_RUN_CYCLES);
		TestKernalReadStatus(psFull->acHCP65[0].GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, &psFull->asStatus[0]);
		if (TestKernalIsDone(&psFull->asStatus[0]) || psFull->acHCP65[0].IsStopped())
		{
			break;
		}
	}
	//The UART's last characters out of its FIFO and shift register.
	for (i = 0; i < 100; i++)
	{
		psFull->cMachine.Run(TEST_UART_RUN_CYCLES);
	}
	cPrinter.Kill();
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		if (psFull->abMade[i])
		{
			TestKernalReadStatus(psFull->acHCP65[i].GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, &psFull->asStatus[i]);
		}
		psFull->abContention[i] = psFull->abMade[i] && psFull->acHCP65[i].IsContention();
	}

	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	psFull->cMachine.Kill();
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		if (psFull->abMade[i])
		{
			psFull->acHCP65[i].Kill();
		}
	}
	psFull->cMainboard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The start of what pfFile has had written to it, checked against
// TEST_HCP65_FULL_PRINTED, and whether szHas is in it (if not NULL) or
// szHasNot isn't.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalFullPrinted(FILE* pfFile, const char* szHas, const char* szHasNot)
{
	char	ac[1024];
	size_t	uiRead;

	fflush(pfFile);
	rewind(pfFile);
	uiRead = fread(ac, 1, sizeof(ac) - 1, pfFile);
	ac[uiRead] = '\0';
	if (getenv("TEST_HCP65_VERBOSE"))
	{
		printf("%s\n", ac);
	}
	if (szHas)
	{
		AssertTrue(strstr(ac, szHas) != NULL);
	}
	if (szHasNot)
	{
		AssertTrue(strstr(ac, szHasNot) == NULL);
	}
	ac[strlen(TEST_HCP65_FULL_PRINTED) < uiRead ? strlen(TEST_HCP65_FULL_PRINTED) : uiRead] = '\0';
	AssertString(TEST_HCP65_FULL_PRINTED, ac);
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal on Mainboard Full (Kernal/MultiprocessingPlan.txt C1 and
// C2): MPU0 boots as on the Small Mainboard, puts OS.SYS and OS2.SYS in
// main memory as the boot block and releases MPU1 and MPU2, whose boot
// loaders copy them from there and start the kernal as satellites; each
// says it is up, and MPU0 runs its start up program (print.exe) as
// before.  Without MPU2's Processor Board MPU0 waits for it in vain and
// goes on with MPU1.  C3: MPU0's check of the messages (uiMessages) finds
// each satellite answering a ping, MPU1 and MPU2 pinging each other
// through MPU0, and each writing main memory without stopping while
// MPU0's card DMA runs in MPU0's own slot, and no processor sees
// Contention (Q23).  C4:
// each satellite reads OS.SYS's size and first bytes through calls MPU0
// runs for it.  C5 and C8: each satellite starts its boards' built in
// drivers and loads the others from files MPU0 reads into main memory;
// MPU0's list of boards (print.exe 6) has MPU1's UART Board after its own,
// and nothing of MPU2's, which has no boards, or isn't fitted, nor of
// MPU1's when it is fitted but never runs.  C9: each satellite's check
// uses its own main memory heap, whose banks it asks MPU0 for: once for
// its first allocation, and again for a larger one.  C13: each satellite
// has MPU0 load the maths tables (they are on the card), and maps them
// from MPU0's banks.  C1: MPU0's start up program (print.exe 7) runs
// print.exe 8 on each satellite that is up, which reads its own size
// through MPU0, and waits for it; a start on one that isn't up fails.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalFull(STestKernal* psKernal)
{
	STestFull	sFull;
	FILE*		pfFile;

	if (!TestKernalCopyBlankCard(TEST_HCP65_FULL_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_FULL_CARD_IMAGE, TEST_HCP65_PRINT_PATH, TEST_HCP65_PRINT_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_FULL_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER) ||
		!TestKernalPutTables(TEST_HCP65_FULL_CARD_IMAGE) ||
		!FatPutFileOnImage(TEST_HCP65_FULL_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)TEST_HCP65_FULL_STARTUP, strlen(TEST_HCP65_FULL_STARTUP)))
	{
		AssertTrue(false);
		return;
	}
	//All three.
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootFull(psKernal, &sFull, TEST_HCP65_FULL_MACHINE, pfFile, 0);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sFull.asStatus[0].uiState);
		AssertInt(0, sFull.asStatus[0].uiExitCode);
		AssertInt(0x07, sFull.asStatus[0].uiProcessors);
		AssertInt(TEST_KERNAL_STATE_SATELLITE, sFull.asStatus[1].uiState);
		AssertInt(TEST_KERNAL_STATE_SATELLITE, sFull.asStatus[2].uiState);
		AssertInt(0, sFull.asStatus[1].uiProcessors);
		AssertInt((TEST_KERNAL_MESSAGES_PONG << 1) | (TEST_KERNAL_MESSAGES_PONG << 2) | TEST_KERNAL_MESSAGES_RELAYED |
				  (TEST_KERNAL_MESSAGES_WROTE << 1) | (TEST_KERNAL_MESSAGES_WROTE << 2) |
				  (TEST_KERNAL_MESSAGES_CALLED << 1) | (TEST_KERNAL_MESSAGES_CALLED << 2) |
				  (TEST_KERNAL_MESSAGES_HEAP << 1) | (TEST_KERNAL_MESSAGES_HEAP << 2), sFull.asStatus[0].uiMessages);
		AssertFalse(sFull.abContention[0]);
		AssertFalse(sFull.abContention[1]);
		AssertFalse(sFull.abContention[2]);

		//A satellite's boards are its own sockets': MPU1 has its UART Board, MPU2 none.
		AssertTrue((sFull.asStatus[1].uiDevices & (1 << TEST_HCP65_FULL_UART_SOCKET)) != 0);
		AssertInt(0, sFull.asStatus[2].uiDevices);

		//C13: each satellite had MPU0 load the maths tables, and maps MPU0's banks.
		AssertInt(0x06, sFull.asStatus[0].uiTables);

		//C9: each satellite's banks are its pool, which MPU0 gave it as its heap asked.
		AssertInt(TEST_KERNAL_POOL_BANKS, sFull.asStatus[1].uiMainBanks);
		AssertInt(TEST_KERNAL_POOL_BANKS, sFull.asStatus[2].uiMainBanks);

		//C5: MPU1 loaded its UART Board's driver from the file MPU0 read, and the board is in MPU0's list.
		AssertInt(TEST_KERNAL_SATELLITE_UART, sFull.asStatus[0].uiSatelliteDrivers);
		AssertInt((1 << TEST_HCP65_FULL_UART_SOCKET), sFull.asStatus[1].uiLoadedDrivers);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU1_UART, "Board 2:");
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU1_RAN, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU2_RAN, NULL);
		fclose(pfFile);
	}

	//MPU2 not fitted.
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootFull(psKernal, &sFull, TEST_HCP65_FULL_TWO_MACHINE, pfFile, 0);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sFull.asStatus[0].uiState);
		AssertInt(0x03, sFull.asStatus[0].uiProcessors);
		AssertInt(TEST_KERNAL_STATE_SATELLITE, sFull.asStatus[1].uiState);
		AssertInt((TEST_KERNAL_MESSAGES_PONG << 1) | (TEST_KERNAL_MESSAGES_WROTE << 1) | (TEST_KERNAL_MESSAGES_CALLED << 1) | (TEST_KERNAL_MESSAGES_HEAP << 1), sFull.asStatus[0].uiMessages);
		AssertFalse(sFull.abContention[0]);
		AssertFalse(sFull.abContention[1]);
		AssertInt(TEST_KERNAL_SATELLITE_UART, sFull.asStatus[0].uiSatelliteDrivers);
		AssertInt(0x02, sFull.asStatus[0].uiTables);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU1_UART, "Board 2:");
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU1_RAN, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU2_NONE, NULL);
		fclose(pfFile);
	}

	//MPU1 fitted, with its UART Board, but never run: MPU0 finds it isn't up, and lists none of its boards.
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootFull(psKernal, &sFull, TEST_HCP65_FULL_MACHINE, pfFile, 1 << 1);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sFull.asStatus[0].uiState);
		AssertInt(0x05, sFull.asStatus[0].uiProcessors);
		AssertInt(0, sFull.asStatus[0].uiSatelliteDrivers);
		AssertInt(0x04, sFull.asStatus[0].uiTables);
		AssertInt(TEST_KERNAL_STATE_SATELLITE, sFull.asStatus[2].uiState);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU2_RAN, "Board 1:");
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU1_NONE, NULL);
		fclose(pfFile);
	}
}

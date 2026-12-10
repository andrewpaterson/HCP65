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
#define TEST_HCP65_FULL_STARTUP		TEST_HCP65_PRINT_PATH " 0\r\nconsole uart\r\n"
#define TEST_HCP65_FULL_PRINTED		"Total Failed: 0\n"		//print.exe's first line (TEST_HCP65_PRINT_TEXT's).

//MPU0's check of the messages and pauses (Kernal/KernalProcessors.h's KERNAL_MESSAGES_*).
#define TEST_KERNAL_MESSAGES_PONG		0x0001		//<< n: MPUn answered a ping.
#define TEST_KERNAL_MESSAGES_RELAYED	0x0008		//MPU1 and MPU2 pinged each other through MPU0.
#define TEST_KERNAL_MESSAGES_PAUSED		0x0010		//<< n: MPUn wrote main memory throughout and paused around a DMA.
#define TEST_KERNAL_MESSAGES_CALLED		0x0100		//<< n: MPUn's forwarded file calls found what MPU0 finds.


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
// processor not fitted is left out of the machine.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalBootFull(STestKernal* psKernal, STestFull* psFull, const char* szMachine, FILE* pfFile)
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
			AssertTrue(psFull->cMachine.AddProcessor(&psFull->acHCP65[i]));
		}
	}

	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&psFull->cMainboard, TEST_HCP65_LARGE_SD_SOCKET, HCP65_SD_NAME);
	pcUART = (CHCP65UARTBoard*)TestKernalBoard(&psFull->cMainboard, TEST_HCP65_LARGE_UART_SOCKET, HCP65_UART_NAME);
	cPrinter.Init(pfFile);
	cPrinter.Attach(pcUART->GetTTL());
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		if (psFull->abMade[i])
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
// TEST_HCP65_FULL_PRINTED.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalFullPrinted(FILE* pfFile)
{
	char	ac[1024];
	size_t	uiRead;

	fflush(pfFile);
	rewind(pfFile);
	uiRead = fread(ac, 1, sizeof(ac) - 1, pfFile);
	ac[uiRead] = '\0';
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
// through MPU0, and each pausing around the card's DMA while it writes
// main memory without stopping, and no processor sees Contention.  C4:
// each satellite reads OS.SYS's size and first bytes through calls MPU0
// runs for it.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalFull(STestKernal* psKernal)
{
	STestFull	sFull;
	FILE*		pfFile;

	if (!TestKernalCopyBlankCard(TEST_HCP65_FULL_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_FULL_CARD_IMAGE, TEST_HCP65_PRINT_PATH, TEST_HCP65_PRINT_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_FULL_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER) ||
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
		TestKernalBootFull(psKernal, &sFull, TEST_HCP65_FULL_MACHINE, pfFile);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sFull.asStatus[0].uiState);
		AssertInt(0, sFull.asStatus[0].uiExitCode);
		AssertInt(0x07, sFull.asStatus[0].uiProcessors);
		AssertInt(TEST_KERNAL_STATE_SATELLITE, sFull.asStatus[1].uiState);
		AssertInt(TEST_KERNAL_STATE_SATELLITE, sFull.asStatus[2].uiState);
		AssertInt(0, sFull.asStatus[1].uiProcessors);
		AssertInt((TEST_KERNAL_MESSAGES_PONG << 1) | (TEST_KERNAL_MESSAGES_PONG << 2) | TEST_KERNAL_MESSAGES_RELAYED |
				  (TEST_KERNAL_MESSAGES_PAUSED << 1) | (TEST_KERNAL_MESSAGES_PAUSED << 2) |
				  (TEST_KERNAL_MESSAGES_CALLED << 1) | (TEST_KERNAL_MESSAGES_CALLED << 2), sFull.asStatus[0].uiMessages);
		AssertFalse(sFull.abContention[0]);
		AssertFalse(sFull.abContention[1]);
		AssertFalse(sFull.abContention[2]);

		//A satellite's boards are its own sockets': MPU1 has its UART Board, MPU2 none.
		AssertTrue((sFull.asStatus[1].uiDevices & (1 << TEST_HCP65_FULL_UART_SOCKET)) != 0);
		AssertInt(0, sFull.asStatus[2].uiDevices);
		TestKernalFullPrinted(pfFile);
		fclose(pfFile);
	}

	//MPU2 not fitted.
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootFull(psKernal, &sFull, TEST_HCP65_FULL_TWO_MACHINE, pfFile);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sFull.asStatus[0].uiState);
		AssertInt(0x03, sFull.asStatus[0].uiProcessors);
		AssertInt(TEST_KERNAL_STATE_SATELLITE, sFull.asStatus[1].uiState);
		AssertInt((TEST_KERNAL_MESSAGES_PONG << 1) | (TEST_KERNAL_MESSAGES_PAUSED << 1) | (TEST_KERNAL_MESSAGES_CALLED << 1), sFull.asStatus[0].uiMessages);
		AssertFalse(sFull.abContention[0]);
		AssertFalse(sFull.abContention[1]);
		TestKernalFullPrinted(pfFile);
		fclose(pfFile);
	}
}

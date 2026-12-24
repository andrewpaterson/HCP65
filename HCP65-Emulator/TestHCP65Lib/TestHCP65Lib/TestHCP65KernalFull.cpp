#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BaseLib/FatImageFile.h"
#include "HCP65Lib/HCP65DebugTarget.h"
#include "ThreadLib/SharedMemoryChannel.h"
#include "EmulatorDebugLib/DebugServer.h"
#include "EmulatorDebugLib/DebugClient.h"
#include "TestLib/Assert.h"
#include "HCP65Lib/HCP65Machine.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65Blitter.h"
#include "HCP65Lib/HCP65Graphics.h"
#include "HCP65Lib/HCP65UART.h"
#include "HCP65Lib/HCP65UARTPrinter.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"
#include "TestHCP65Channel.h"
#include "TestHCP65KernalCopies.h"


#define TEST_HCP65_FULL_CARD_IMAGE	TestKernalOutput("FullCard.img")
#define TEST_HCP65_FULL_STARTUP		TEST_HCP65_PRINT_PATH " 7\r\nconsole uart\r\n"
#define TEST_HCP65_FULL_DEBUG_CARD_IMAGE	TestKernalOutput("FullDebugCard.img")
#define TEST_HCP65_FULL_PRINTED		"Board 0:3 SD Card Board"	//print.exe 7's first line: the boards, MPU0's first.
#define TEST_HCP65_FULL_MPU1_RAN	"MPU1 start 0 as 1:255, wait 5, exit 8\n"	//print.exe 8 on MPU1: started, its ID 1:$FF,
#define TEST_HCP65_FULL_MPU2_RAN	"MPU2 start 0 as 2:255, wait 5, exit 8\n"	//it exited with 8, having read its size through MPU0
																			//and written to the boards, and time() gave
																			//MPU0's clock's time.
#define TEST_HCP65_FULL_MPU2_NO_MPU1	"MPU2 start 0 as 2:255, wait 5, exit 48\n"	//MPU1's board gave KERNAL_DEVICE_NOT_FOUND.
#define TEST_HCP65_FULL_MPU1_TTL	"MPU1 TTL 0, handle 258\n"		//MPU0's line to MPU1's board: MPU1's handle $0102.
#define TEST_HCP65_FULL_NO_MPU1_TTL	"MPU1 TTL 8, handle 0\n"		//MPU1 isn't up: KERNAL_DEVICE_NOT_FOUND.
//C10 and C15: print.exe 7's five programs started without naming a processor, each on the least busy (2 for a
//program running, 1 for one sleeping, MPU0 when as busy), every program listed, and the five ended.
#define TEST_HCP65_FULL_PLACED	"Placed on 1 2 1 2 0\n"	\
									"Program 0:255 \\print.exe\n"	\
									"Program 0:254 \\print.exe\n"	\
									"Program 1:255 \\print.exe\n"	\
									"Program 1:254 \\print.exe\n"	\
									"Program 2:255 \\print.exe\n"	\
									"Program 2:254 \\print.exe\n"	\
									"Ended 5:65534 5:65534 5:65534 5:65534 5:65534\n"
//MPU2 not fitted.
#define TEST_HCP65_FULL_PLACED_TWO	"Placed on 1 1 0 1 0\n"	\
									"Program 0:255 \\print.exe\n"	\
									"Program 0:254 \\print.exe\n"	\
									"Program 0:253 \\print.exe\n"	\
									"Program 1:255 \\print.exe\n"	\
									"Program 1:254 \\print.exe\n"	\
									"Program 1:253 \\print.exe\n"	\
									"Ended 5:65534 5:65534 5:65534 5:65534 5:65534\n"
//MPU1 held.
#define TEST_HCP65_FULL_PLACED_HELD	"Placed on 2 2 0 2 0\n"	\
									"Program 0:255 \\print.exe\n"	\
									"Program 0:254 \\print.exe\n"	\
									"Program 0:253 \\print.exe\n"	\
									"Program 2:255 \\print.exe\n"	\
									"Program 2:254 \\print.exe\n"	\
									"Program 2:253 \\print.exe\n"	\
									"Ended 5:65534 5:65534 5:65534 5:65534 5:65534\n"
//C11: print.exe 7 shares a block, and print.exe 13 on MPU1 maps it, reads what MPU0 wrote and writes back, and shares
//its own, which MPU0 maps and reads, and still reads after MPU1's program ended.  Both IDs are free again after: MPU1's
//block was freed only when MPU0, the last to map it, unmapped it.
#define TEST_HCP65_FULL_SHARED	"Shared 0 as 1, MPU1 start 0\n"	\
									"MPU1 wrote \"read From MPU0\", shared 2, mapped 0: \"MPU1's block\"\n"	\
									"MPU1 exit 13, then \"MPU1's block, later\"\n"	\
									"Again 0:1 0:2\n"
#define TEST_HCP65_FULL_SHARED_HELD	"Shared 0 as 1, MPU1 start 18\n"	\
										"Again 0:1 0:2\n"	//MPU1 isn't up: KERNAL_RESULT_NO_PROCESSOR.
//C12: print.exe 14 on MPU1, sharing the console, writes to it and its screen calls run on MPU0 (its image's handle
//its own, and the image it left freed when it ended, so print.exe 7 can have all 64); then print.exe 14 on MPU1 without
//sharing writes nothing until print.exe 7 gives it the console, which comes back to print.exe 7 when it ends.
#define TEST_HCP65_FULL_CONSOLE	"MPU1 shares the console, image 0, removed 0 here\n"	\
									"Sharing 0, exit 14, images 64\n"	\
									"MPU1 has the console 1, wait 7\n"	\
									"Gave 0, exit 15, console 1\n"
#define TEST_HCP65_FULL_DROPPED	"MPU1 in the background"
#define TEST_HCP65_FULL_CONSOLE_HELD	"Sharing 18, exit 0, images 64\n"	\
										"Console start 18\n"
#define TEST_HCP65_FULL_PORTS		3								//The UART Boards' ports the test watches:
#define TEST_HCP65_FULL_MPU0_RS232	0								//MPU0's RS232,
#define TEST_HCP65_FULL_MPU1_TTL_PORT	1							//MPU1's TTL
#define TEST_HCP65_FULL_MPU1_RS232	2								//and RS232.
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
	uint32				auiSeldomJump[HCP65_MAINBOARD_MAX_PROCESSORS];	//Where its trampoline into the seldom code goes.
	FILE*				apfPorts[TEST_HCP65_FULL_PORTS];	//What each port the test watches had written to it.
};


//////////////////////////////////////////////////////////////////////////
//
// Boots szMachine (Full.xml or FullTwo.xml) with the Full card until
// MPU0's start up program has exited, its console's text (MPU0's UART
// Board's TTL port) going to pfFile.  Each processor's status is read
// into psFull->asStatus at the end, and whether it saw Contention; a
// processor not fitted is left out of the machine, and so is one held
// (bit n of uiHeld for MPUn): fitted, but never run.  It is given
// iMaxRuns of TEST_UART_RUN_CYCLES, a hundredth of a second each.
// pcWatch runs the machine if it isn't NULL.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalBootFull(STestKernal* psKernal, STestFull* psFull, const char* szMachine, FILE* pfFile, uint8 uiHeld, int iMaxRuns, CTestKernalFullWatch* pcWatch)
{
	CHCP65SDCard*		pcSDCard;
	CHCP65UARTBoard*	pcUART;
	CHCP65UARTPrinter	cPrinter;
	CHCP65UARTPrinter	acPorts[TEST_HCP65_FULL_PORTS];
	CHCP65UARTBoard*	pcUART1;
	uint8*				puiJump;
	int					i;

	memset(psFull->asStatus, 0, sizeof(psFull->asStatus));
	memset(psFull->auiSeldomJump, 0, sizeof(psFull->auiSeldomJump));
	memset(psFull->apfPorts, 0, sizeof(psFull->apfPorts));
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
	for (i = 0; i < TEST_HCP65_FULL_PORTS; i++)
	{
		psFull->apfPorts[i] = tmpfile();
		acPorts[i].Init(psFull->apfPorts[i]);
	}
	acPorts[TEST_HCP65_FULL_MPU0_RS232].Attach(pcUART->GetRS232());
	if (psFull->abMade[1])
	{
		pcUART1 = (CHCP65UARTBoard*)psFull->cMainboard.GetBoard(TEST_HCP65_FULL_UART_SOCKET, 1);
		AssertString(HCP65_UART_NAME, psFull->cMainboard.GetBoardType(TEST_HCP65_FULL_UART_SOCKET, 1));
		acPorts[TEST_HCP65_FULL_MPU1_TTL_PORT].Attach(pcUART1->GetTTL());
		acPorts[TEST_HCP65_FULL_MPU1_RS232].Attach(pcUART1->GetRS232());
	}
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		if (psFull->abMade[i] && !(uiHeld & (1 << i)))
		{
			TestKernalStart(&psFull->acHCP65[i], psKernal);
			psFull->acHCP65[i].GetDebugPort()->Watch(false);
		}
	}
	psFull->cMachine.Reset();
	if (pcWatch)
	{
		pcWatch->Attach(&psFull->cMainboard, psFull->acHCP65);
	}

	for (i = 0; i < iMaxRuns; i++)
	{
		if (pcWatch)
		{
			pcWatch->Run(&psFull->cMachine, TEST_UART_RUN_CYCLES);
		}
		else
		{
			psFull->cMachine.Run(TEST_UART_RUN_CYCLES);
		}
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
	for (i = 0; i < TEST_HCP65_FULL_PORTS; i++)
	{
		acPorts[i].Kill();
	}
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		if (psFull->abMade[i])
		{
			TestKernalReadStatus(psFull->acHCP65[i].GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, &psFull->asStatus[i]);
			puiJump = &psFull->acHCP65[i].GetMPURAM()[psKernal->uiSeldomJump];
			psFull->auiSeldomJump[i] = (uint32)puiJump[1] | ((uint32)puiJump[2] << 8) | ((uint32)puiJump[3] << 16);
		}
		psFull->abContention[i] = psFull->abMade[i] && psFull->acHCP65[i].IsContention();
	}

	if (pcWatch)
	{
		pcWatch->Detach();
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
// See the header.
//
//////////////////////////////////////////////////////////////////////////
uint16 TestKernalRunFull(STestKernal* psKernal, const char* szMachine, FILE* pfFile, int iMaxRuns, CTestKernalFullWatch* pcWatch)
{
	STestFull	sFull;
	int			i;

	TestKernalBootFull(psKernal, &sFull, szMachine, pfFile, 0, iMaxRuns, pcWatch);
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sFull.asStatus[0].uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sFull.asStatus[0].uiBootResult);
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		AssertFalse(sFull.abContention[i]);
	}
	for (i = 0; i < TEST_HCP65_FULL_PORTS; i++)
	{
		if (sFull.apfPorts[i])
		{
			fclose(sFull.apfPorts[i]);
		}
	}
	return sFull.asStatus[0].uiExitCode;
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
	char	ac[4096];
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
// What the UART Boards' ports the test watches had written to them
// (C5): all of it, and each file closed.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalFullPorts(STestFull* psFull, const char* szMPU0RS232, const char* szMPU1TTL, const char* szMPU1RS232)
{
	const char*	aszExpected[TEST_HCP65_FULL_PORTS];
	char		ac[256];
	size_t		uiRead;
	int			i;

	aszExpected[TEST_HCP65_FULL_MPU0_RS232] = szMPU0RS232;
	aszExpected[TEST_HCP65_FULL_MPU1_TTL_PORT] = szMPU1TTL;
	aszExpected[TEST_HCP65_FULL_MPU1_RS232] = szMPU1RS232;
	for (i = 0; i < TEST_HCP65_FULL_PORTS; i++)
	{
		AssertNotNull(psFull->apfPorts[i]);
		if (psFull->apfPorts[i])
		{
			fflush(psFull->apfPorts[i]);
			rewind(psFull->apfPorts[i]);
			uiRead = fread(ac, 1, sizeof(ac) - 1, psFull->apfPorts[i]);
			ac[uiRead] = '\0';
			AssertString(aszExpected[i], ac);
			fclose(psFull->apfPorts[i]);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal on Mainboard Full: MPU0 boots as on the Small Mainboard, puts
// OS.SYS and OS2.SYS in main memory as the boot block and releases MPU1 and
// MPU2, whose boot loaders copy them from there and start the kernal as
// satellites; each says it is up, and MPU0 runs its start up program
// (print.exe) as before.  Without MPU2's Processor Board MPU0 waits for it
// in vain and goes on with MPU1.  MPU0's check of the messages (uiMessages)
// finds each satellite answering a ping, MPU1 and MPU2 pinging each other
// through MPU0, and each writing main memory without stopping while MPU0's
// card DMA runs in MPU0's own slot, and no processor sees Contention (a
// board's DMA in MPU0's sockets meets only MPU0, as the user ruled).  Each
// satellite reads OS.SYS's size and first bytes through calls MPU0 runs for
// it.  Each satellite starts its boards' built in drivers and loads the
// others from files MPU0 reads into main memory; MPU0's list of boards
// (print.exe 6) has MPU1's UART Board after its own, and nothing of MPU2's,
// which has no boards, or isn't fitted, nor of MPU1's when it is fitted but
// never runs.  Each satellite's check uses its own main memory heap, whose
// banks it asks MPU0 for: once for its first allocation, and again for a
// larger one.  Each satellite has MPU0 load the maths tables (they are on
// the card), and maps them from MPU0's banks.  MPU0's start up program
// (print.exe 7) runs print.exe 8 on each satellite that is up, which reads
// its own size through MPU0, and waits for it; a start on one that isn't up
// fails.  Each satellite's program writes to MPU0's UART Board and MPU1's
// (MPU2's through MPU0), and MPU0's to MPU1's; one on a processor that
// isn't up gives KERNAL_DEVICE_NOT_FOUND.  MPU1's program leaves a port of
// MPU0's board and a file open, which MPU0 closes when it ends.  Programs
// started without naming a processor go to the least busy one.  The list of
// programs has every processor's, and a program on another processor is
// ended through its ID.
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
		TestKernalBootFull(psKernal, &sFull, TEST_HCP65_FULL_MACHINE, pfFile, 0, TEST_HCP65_MAX_RUNS, NULL);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sFull.asStatus[0].uiState);
		AssertInt(0, sFull.asStatus[0].uiExitCode);
		AssertInt(0x07, sFull.asStatus[0].uiProcessors);
		AssertInt(TEST_KERNAL_STATE_SATELLITE, sFull.asStatus[1].uiState);
		AssertInt(TEST_KERNAL_STATE_SATELLITE, sFull.asStatus[2].uiState);
		AssertInt(0, sFull.asStatus[1].uiProcessors);
		AssertLong(HCP65_DEFAULT_CLOCK_RATE, sFull.asStatus[0].uiClockRate);	//Each processor measured its own clock.
		AssertLong(HCP65_DEFAULT_CLOCK_RATE, sFull.asStatus[1].uiClockRate);
		AssertLong(HCP65_DEFAULT_CLOCK_RATE, sFull.asStatus[2].uiClockRate);
		AssertInt((TEST_KERNAL_MESSAGES_PONG << 1) | (TEST_KERNAL_MESSAGES_PONG << 2) | TEST_KERNAL_MESSAGES_RELAYED |
				  (TEST_KERNAL_MESSAGES_WROTE << 1) | (TEST_KERNAL_MESSAGES_WROTE << 2) |
				  (TEST_KERNAL_MESSAGES_CALLED << 1) | (TEST_KERNAL_MESSAGES_CALLED << 2) |
				  (TEST_KERNAL_MESSAGES_HEAP << 1) | (TEST_KERNAL_MESSAGES_HEAP << 2), sFull.asStatus[0].uiMessages);
		AssertFalse(sFull.abContention[0]);
		AssertFalse(sFull.abContention[1]);
		AssertFalse(sFull.abContention[2]);

		//The satellites call MPU0's seldom code, in main memory, each through its own
		//trampolines, which it pointed there as it started.  Each ran it: PrintTest's argument 8 calls time(), a program
		//call, which is seldom code (TEST_HCP65_FULL_MPU1_RAN and _MPU2_RAN).
		AssertTrue(sFull.auiSeldomJump[0] >= 0x200000);
		AssertIntHex(sFull.auiSeldomJump[0], sFull.auiSeldomJump[1]);
		AssertIntHex(sFull.auiSeldomJump[0], sFull.auiSeldomJump[2]);

		//A satellite's boards are its own sockets': MPU1 has its UART Board, MPU2 none.
		AssertTrue((sFull.asStatus[1].uiDevices & (1 << TEST_HCP65_FULL_UART_SOCKET)) != 0);
		AssertInt(0, sFull.asStatus[2].uiDevices);

		//C13: each satellite had MPU0 load the maths tables, and maps MPU0's banks.
		AssertInt(0x06, sFull.asStatus[0].uiTables);

		//C9: each satellite's banks are its pool, which MPU0 gave it as its heap asked, and more as its programs did.
		AssertTrue(sFull.asStatus[1].uiMainBanks > TEST_KERNAL_POOL_BANKS);
		AssertTrue(sFull.asStatus[2].uiMainBanks > TEST_KERNAL_POOL_BANKS);

		//C5: MPU1 loaded its UART Board's driver from the file MPU0 read, and the board is in MPU0's list.
		AssertInt(TEST_KERNAL_SATELLITE_UART, sFull.asStatus[0].uiSatelliteDrivers);
		AssertInt((1 << TEST_HCP65_FULL_UART_SOCKET), sFull.asStatus[1].uiLoadedDrivers);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU1_UART, "Board 2:");
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU1_RAN, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU2_RAN, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU1_TTL, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_PLACED, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_SHARED, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_CONSOLE, TEST_HCP65_FULL_DROPPED);
		fclose(pfFile);

		//C5: each satellite wrote to MPU0's board and MPU1's (MPU2's through MPU0), and MPU0 to MPU1's.  C6: MPU1 left
		//MPU0's RS232 port open, and MPU0 closed it when MPU1's process ended, so MPU2 could open it.
		TestKernalFullPorts(&sFull, "MPU1 to MPU0\nMPU2 to MPU0\n", "MPU0 to MPU1\n", "MPU1 to MPU1\nMPU2 to MPU1\n");
	}

	//MPU2 not fitted.
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootFull(psKernal, &sFull, TEST_HCP65_FULL_TWO_MACHINE, pfFile, 0, TEST_HCP65_MAX_RUNS, NULL);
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
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU1_TTL, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_PLACED_TWO, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_SHARED, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_CONSOLE, TEST_HCP65_FULL_DROPPED);
		fclose(pfFile);
		TestKernalFullPorts(&sFull, "MPU1 to MPU0\n", "MPU0 to MPU1\n", "MPU1 to MPU1\n");
	}

	//MPU1 fitted, with its UART Board, but never run: MPU0 finds it isn't up, and lists none of its boards.
	pfFile = tmpfile();
	AssertNotNull(pfFile);
	if (pfFile)
	{
		TestKernalBootFull(psKernal, &sFull, TEST_HCP65_FULL_MACHINE, pfFile, 1 << 1, TEST_HCP65_MAX_RUNS, NULL);
		AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sFull.asStatus[0].uiState);
		AssertInt(0x05, sFull.asStatus[0].uiProcessors);
		AssertInt(0, sFull.asStatus[0].uiSatelliteDrivers);
		AssertInt(0x04, sFull.asStatus[0].uiTables);
		AssertInt(TEST_KERNAL_STATE_SATELLITE, sFull.asStatus[2].uiState);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU2_NO_MPU1, "Board 1:");
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_MPU1_NONE, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_NO_MPU1_TTL, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_PLACED_HELD, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_SHARED_HELD, NULL);
		TestKernalFullPrinted(pfFile, TEST_HCP65_FULL_CONSOLE_HELD, NULL);
		fclose(pfFile);
		TestKernalFullPorts(&sFull, "MPU2 to MPU0\n", "", "");
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The run of the debugged machine until the client has a stop that isn't
// a process's start or a driver's load (which are continued), or until
// MPU0's start up program has exited (false).
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalFullDebugWait(STestFull* psFull, CDebugServer* pcServer, CDebugClient* pcClient)
{
	size	uiStops;
	int		i;

	uiStops = pcClient->NumStops() + 1;
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		pcServer->Tick(TEST_UART_RUN_CYCLES);
		pcClient->Poll(1);
		if (pcClient->NumStops() >= uiStops)
		{
			if ((pcClient->GetStopReason() != DS_Process) && (pcClient->GetStopReason() != DS_Module) && (pcClient->GetStopReason() != DS_Program))
			{
				return true;
			}
			uiStops = pcClient->NumStops() + 1;
			pcClient->Continue();
		}
		TestKernalReadStatus(psFull->acHCP65[0].GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, &psFull->asStatus[0]);
		if (TestKernalIsDone(&psFull->asStatus[0]))
		{
			return false;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The address of szSymbol in the map szMap ("  0x00010ea1 G _main"), 0 if
// it isn't there.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestKernalMapSymbol(const char* szMap, const char* szSymbol)
{
	FILE*			pFile;
	char			szLine[512];
	char			szWant[128];
	const char*		pc;
	uint32			uiAddress;

	snprintf(szWant, sizeof(szWant), " G %s (", szSymbol);
	uiAddress = 0;
	pFile = fopen(szMap, "rb");
	while (pFile && fgets(szLine, sizeof(szLine), pFile))
	{
		pc = strstr(szLine, "0x");
		if (pc && strstr(szLine, szWant))
		{
			uiAddress = (uint32)strtoul(pc, NULL, 16);
			break;
		}
	}
	if (pFile)
	{
		fclose(pFile);
	}
	return uiAddress;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU1 and MPU2 in the debugger, on Mainboard Full with print.exe 7,
// through a debug server as the IDE runs it.  The welcome lists the three
// MPUs, MPU1's and MPU2's each with a Kernel and a User space after MPU0's,
// each MPU in every space.  The whole machine runs: a breakpoint at
// KernalCopCall in MPU1's Kernel space stops it there as MPU1's stop, its
// registers its own and its process one of MPU1's, listed with MPU1 above
// its ID; a step of MPU1 stops one of its instructions on.  A breakpoint at
// print.exe's main in MPU1's User space stops when MPU1 starts one; a step
// over the whole of main from there ends where it returns to, in the same
// process.  The run then goes on to print.exe's end, MPU1's and MPU2's
// programs having run.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalFullDebug(STestKernal* psKernal)
{
	STestFull			sFull;
	CHCP65SDCard*		pcSDCard;
	CHCP65DebugTarget	cTarget;
	CSharedMemoryChannel	cServerChannel;
	CSharedMemoryChannel	cClientChannel;
	CDebugServer		cServer;
	CDebugClient		cClient;
	SDebugProcess*		psProcess;
	CAsmDebugInfo		cProgram;
	SAsmDebugFunction*	psFunction;
	SDebugRange			sRange;
	uint32				uiMain;
	uint32				uiPID;
	bool				bListed;
	size				i;

	//Full.xml names Full's card, which plugging it in inserts before this card replaces it: a blank one, as the Full
	//group may not have run in this part (RunParallel.py).
	if (!TestKernalCopyBlankCard(TEST_HCP65_FULL_CARD_IMAGE) ||
		!TestKernalCopyBlankCard(TEST_HCP65_FULL_DEBUG_CARD_IMAGE) ||
		!TestKernalPutExe(TEST_HCP65_FULL_DEBUG_CARD_IMAGE, TEST_HCP65_PRINT_PATH, TEST_HCP65_PRINT_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false) ||
		!TestKernalPutDriver(TEST_HCP65_FULL_DEBUG_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER) ||
		!TestKernalPutTables(TEST_HCP65_FULL_DEBUG_CARD_IMAGE) ||
		!FatPutFileOnImage(TEST_HCP65_FULL_DEBUG_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)TEST_HCP65_FULL_STARTUP, strlen(TEST_HCP65_FULL_STARTUP)))
	{
		AssertTrue(false);
		return;
	}
	uiMain = TestKernalMapSymbol(TestKernalOutput("print.map"), "_main");
	AssertTrue(uiMain != 0);
	cProgram.Init();
	AssertTrue(cProgram.ReadFile(TestKernalOutput("print.debug")));

	//The machine as TestKernalBootFull makes it, all three fitted.
	memset(sFull.asStatus, 0, sizeof(sFull.asStatus));
	sFull.cMachine.Init();
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		sFull.abMade[i] = false;
		sFull.acHCP65[i].Init(TEST_UART_CLOCK_RATE);
		sFull.abMade[i] = true;
	}
	if (!TestKernalPlugIn(&sFull.cMainboard, &sFull.acHCP65[0], TEST_HCP65_FULL_MACHINE))
	{
		for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
		{
			sFull.acHCP65[i].Kill();
		}
		sFull.cMainboard.Kill();
		sFull.cMachine.Kill();
		cProgram.Kill();
		return;
	}
	sFull.cMachine.SetBurst(sFull.cMainboard.GetBurst());
	AssertTrue(sFull.cMachine.AddProcessor(&sFull.acHCP65[0]));
	for (i = 1; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		AssertTrue(sFull.cMainboard.IsFitted((int)i));
		AssertTrue(sFull.cMainboard.PlugIn(&sFull.acHCP65[i], (int)i));
		AssertTrue(sFull.cMachine.AddProcessor(&sFull.acHCP65[i]));
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&sFull.cMainboard, TEST_HCP65_LARGE_SD_SOCKET, HCP65_SD_NAME);
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	AssertTrue(pcSDCard->InsertCard(TEST_HCP65_FULL_DEBUG_CARD_IMAGE, true, TEST_HCP65_CARD_SOCKET));
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		TestKernalStart(&sFull.acHCP65[i], psKernal);
	}
	sFull.cMachine.Reset();

	cTarget.Init(&sFull.acHCP65[0]);
	cTarget.SetMachine(&sFull.cMachine);
	cServerChannel.Init();
	cClientChannel.Init();
	AssertTrue(TestHCP65ConnectChannel(&cServerChannel, &cClientChannel, "TestHCP65KernalFullDebug"));
	cServer.Init(&cServerChannel, &cTarget);
	cClient.Init(&cClientChannel);
	AssertTrue(cClient.Hello());
	for (i = 0; (i < 100) && (cClient.NumStops() == 0); i++)
	{
		cServer.Tick(TEST_UART_RUN_CYCLES);
		cClient.Poll(1);
	}
	AssertInt(DS_Start, cClient.GetStopReason());

	//The welcome: the three MPUs, MPU1's and MPU2's spaces after MPU0's.
	AssertTrue(cClient.HasProcessors());
	AssertSize(3, cClient.NumProcessors());
	AssertString("MPU0", cClient.GetProcessorTitle(0));
	AssertString("MPU1", cClient.GetProcessorTitle(1));
	AssertString("MPU2", cClient.GetProcessorTitle(2));
	AssertInt(DEBUG_SPACE_ANY, cClient.GetProcessorSpace(1));
	AssertInt(DEBUG_SPACE_ANY, cClient.GetProcessorSpace(2));
	AssertString("Kernel", cClient.GetBreakpointSpaceName(0));
	AssertString("MPU1 Kernel", cClient.GetBreakpointSpaceName(2));
	AssertString("MPU1 User", cClient.GetBreakpointSpaceName(3));
	AssertString("MPU2 User", cClient.GetBreakpointSpaceName(5));

	//A kernal call on MPU1: its stop, its registers, its process.
	AssertTrue(cClient.AddBreakpoint(psKernal->uiCopCall, true, 3));
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalFullDebugWait(&sFull, &cServer, &cClient));
	AssertInt(DS_Breakpoint, cClient.GetStopReason());
	AssertInt(1, cClient.GetStopProcessor());
	AssertIntHex(psKernal->uiCopCall, cClient.GetStopAddress());
	AssertInt(1, cClient.GetRegistersProcessor());
	AssertIntHex(psKernal->uiCopCall & 0xFFFF, (uint32)cClient.GetRegisterValue(DW65C816R_PC));
	AssertIntHex(psKernal->uiCopCall, sFull.acHCP65[1].GetMPU()->GetProgramAddress());
	uiPID = (uint32)cClient.GetRegisterValue(HCP65_DEBUG_REGISTER_PROCESS);
	AssertIntHex((uint32)sFull.acHCP65[1].GetProcessID(), uiPID);
	bListed = false;
	for (i = 0; i < cClient.NumProcesses(); i++)
	{
		psProcess = cClient.GetProcess(i);
		bListed |= psProcess->uiProcess == ((1 << HCP65_DEBUG_PROCESSOR_SHIFT) | uiPID);
	}
	AssertTrue(bListed);

	//A step of MPU1: one of its instructions on, as its stop.
	AssertTrue(cClient.RemoveBreakpoint(psKernal->uiCopCall, 3));
	AssertTrue(cClient.Step(1, 1));
	AssertTrue(TestKernalFullDebugWait(&sFull, &cServer, &cClient));
	AssertInt(DS_Step, cClient.GetStopReason());
	AssertInt(1, cClient.GetStopProcessor());
	AssertTrue(cClient.GetStopAddress() != psKernal->uiCopCall);
	AssertIntHex(sFull.acHCP65[1].GetMPU()->GetProgramAddress(), cClient.GetStopAddress());

	//print.exe's main in MPU1's User space: the next print.exe MPU1 starts stops there.
	AssertTrue(cClient.AddBreakpoint(uiMain, true, 4));
	AssertTrue(cClient.Continue());
	AssertTrue(TestKernalFullDebugWait(&sFull, &cServer, &cClient));
	AssertInt(DS_Breakpoint, cClient.GetStopReason());
	AssertInt(1, cClient.GetStopProcessor());
	AssertIntHex(uiMain, cClient.GetStopAddress());
	AssertFalse(sFull.acHCP65[1].IsKernelMode());
	AssertTrue(cClient.RemoveBreakpoint(uiMain, 4));

	//D2: a step over the whole of main on MPU1 stays in its process, though main's console calls go into the kernal and
	//sleep there (MPU0 answers them), MPU1's scheduler free to run another meanwhile: it ends where main returned to, in
	//the same process, in user mode.
	uiPID = (uint32)sFull.acHCP65[1].GetProcessID();
	psFunction = cProgram.GetRecords()->FindFunction(uiMain);
	AssertNotNull(psFunction);
	if (psFunction)
	{
		sRange.uiStart = psFunction->sStart.uiOffset;
		sRange.uiEnd = psFunction->uiEnd;
		AssertTrue(cClient.StepRange(&sRange, 1, true, 1));
		AssertTrue(TestKernalFullDebugWait(&sFull, &cServer, &cClient));
		AssertInt(DS_Step, cClient.GetStopReason());
		AssertInt(1, cClient.GetStopProcessor());
		AssertIntHex(uiPID, (uint32)sFull.acHCP65[1].GetProcessID());
		AssertFalse(sFull.acHCP65[1].IsKernelMode());
		AssertTrue((cClient.GetStopAddress() < sRange.uiStart) || (cClient.GetStopAddress() >= sRange.uiEnd));
	}

	//On to the end.
	AssertTrue(cClient.Continue());
	for (i = 0; i < TEST_HCP65_MAX_RUNS * 4; i++)
	{
		cServer.Tick(TEST_UART_RUN_CYCLES);
		cClient.Poll(1);
		if (cClient.IsStopped())
		{
			cClient.Continue();
		}
		TestKernalReadStatus(sFull.acHCP65[0].GetMPURAM(), TEST_KERNAL_STATUS_ADDRESS, &sFull.asStatus[0]);
		if (TestKernalIsDone(&sFull.asStatus[0]) || sFull.acHCP65[0].IsStopped())
		{
			break;
		}
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sFull.asStatus[0].uiState);
	AssertInt(0, sFull.asStatus[0].uiExitCode);
	AssertInt(0x07, sFull.asStatus[0].uiProcessors);

	cClient.Kill();
	cServer.Kill();
	cClientChannel.Kill();
	cServerChannel.Kill();
	cTarget.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	sFull.cMachine.Kill();
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		sFull.acHCP65[i].Kill();
	}
	sFull.cMainboard.Kill();
	cProgram.Kill();
}

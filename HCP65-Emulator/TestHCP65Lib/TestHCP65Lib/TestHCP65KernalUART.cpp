#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BaseLib/ArrayUint8.h"
#include "HCP65Lib/HCP65DebugPort.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65UART.h"
#include "TestLib/Assert.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"


//////////////////////////////////////////////////////////////////////////
//
// Copies the blank SD card image to Output/UARTCard.img and puts the UART
// Board's test program (HCP65/UARTTest) on it as \uarttest.exe and its driver
// (HCP65/Drivers/UARTBoard) as \OS\Drivers\UART.DRV.
//
//////////////////////////////////////////////////////////////////////////
static bool TestKernalPutUARTFiles(void)
{
	if (!TestKernalCopyBlankCard(TEST_HCP65_UART_CARD_IMAGE))
	{
		return false;
	}
	if (!TestKernalPutExe(TEST_HCP65_UART_CARD_IMAGE, TEST_HCP65_UART_PROGRAM_PATH, TEST_HCP65_UART_PROGRAM, NULL, HCP65_EXE_DEFAULT_HEAP, false))
	{
		return false;
	}
	return TestKernalPutDriver(TEST_HCP65_UART_CARD_IMAGE, TEST_HCP65_UART_DRIVER_PATH, TEST_HCP65_UART_DRIVER);
}


//////////////////////////////////////////////////////////////////////////
//
// UARTTest.cpp's patterns: uiLength bytes from uiFirst, uiStep more each.
//
//////////////////////////////////////////////////////////////////////////
static void TestKernalUARTPattern(uint8* puiDest, uint32 uiLength, uint8 uiFirst, uint8 uiStep)
{
	uint32	i;

	for (i = 0; i < uiLength; i++)
	{
		puiDest[i] = uiFirst;
		uiFirst = (uint8)(uiFirst + uiStep);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Boots the kernal ROM, at the real board's 25MHz, with the SD Card Board
// (holding Output/UARTCard.img) and the UART Board, whose two ports'
// far ends the test plays.  UARTTest.cpp, as \uarttest.exe, checks the driver
// and exits 0 if it all did what it should:
//  - Both ports open, the board shows open, and the driver refuses what it
//    doesn't take.  Nothing has arrived, so a read takes nothing.
//  - The TTL port in loopback gets back what it sends.
//  - With the RS232 port closed, a child process (uarttest.exe again) can't
//    open the TTL port but can open the RS232 port; it sends "CHILD" and
//    exits without closing it, and the kernal lets it go.
//  - The RS232 port with RTS/CTS sends 1000 bytes in one write, then the
//    far end sends it 2000, which it takes a full buffer at a time: the
//    UART turns RTS off and the far end waits.
//  - The TTL port at 9600 7E1 echoes 50 bytes xor $20.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalUART(STestKernal* psKernal)
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65SDCard*		pcSDCard;
	CTestPrivateBoard*	pcPrivate;
	CHCP65UARTBoard*	pcUART;
	CHCP65DebugPort*	pcPort;
	CHCP65UART*			pcTTL;
	CHCP65UART*			pcRS232;
	EDebugProcessEvent	eEvent;
	SDebugProcess		sProcess;
	STestKernalStatus	sStatus;
	CArrayUint8			acFromRS232;
	CArrayUint8			acFromTTL;
	uint8				auiBuffer[0x400];
	uint8				auiExpected[TEST_UART_RECEIVED];
	uint8*				puiRAM;
	uint32				uiStatus;
	size				uiCount;
	int					i;
	bool				bSentRS232;
	bool				bSentTTL;

	if (!TestKernalPutUARTFiles())
	{
		return;
	}

	//uarttest.exe's argument is 0: it is the parent.
	TestKernalSetStartUp(TEST_HCP65_UART_CARD_IMAGE, TEST_HCP65_UART_PROGRAM_PATH, 0, &uiStatus);

	cHCP65.Init(TEST_UART_CLOCK_RATE);
	if (!TestKernalPlugIn(&cMainboard, &cHCP65, TEST_HCP65_UART_MACHINE))
	{
		cHCP65.Kill();
		cMainboard.Kill();
		return;
	}
	pcSDCard = (CHCP65SDCard*)TestKernalBoard(&cMainboard, TEST_HCP65_SD_SOCKET, HCP65_SD_NAME);
	TestKernalBoard(&cMainboard, TEST_HCP65_MEMORY_SOCKET, HCP65_MEMORY_BOARD_NAME);
	pcPrivate = (CTestPrivateBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_PRIVATE_SOCKET, TEST_HCP65_PRIVATE_TYPE);
	pcUART = (CHCP65UARTBoard*)TestKernalBoard(&cMainboard, TEST_HCP65_UART_SOCKET, HCP65_UART_NAME);
	pcPort = cHCP65.GetDebugPort();
	TestKernalStart(&cHCP65, psKernal);

	//The far ends: the RS232 port's has RTS and DTR on (its CTS and DSR) and DCD off; the TTL port's has RTS on.
	pcTTL = pcUART->GetTTL();
	pcRS232 = pcUART->GetRS232();
	pcRS232->HostSetCTS(true);
	pcRS232->HostSetDSR(true);
	pcTTL->HostSetCTS(true);

	acFromRS232.Init();
	acFromTTL.Init();
	bSentRS232 = false;
	bSentTTL = false;
	puiRAM = cHCP65.GetMPURAM();
	for (i = 0; i < TEST_UART_MAX_RUNS; i++)
	{
		cHCP65.Run(TEST_UART_RUN_CYCLES);

		do
		{
			uiCount = pcRS232->HostReceive(auiBuffer, sizeof(auiBuffer));
			acFromRS232.Add(auiBuffer, uiCount);
		}
		while (uiCount > 0);
		do
		{
			uiCount = pcTTL->HostReceive(auiBuffer, sizeof(auiBuffer));
			acFromTTL.Add(auiBuffer, uiCount);
		}
		while (uiCount > 0);

		//Once the RS232 port has had "CHILD" and the first pattern, the far end sends the second.  The TTL port's far
		//end sends once the port is at 9600 7E1.
		if (!bSentRS232 && (acFromRS232.NumElements() >= 5 + TEST_UART_SENT))
		{
			TestKernalUARTPattern(auiExpected, TEST_UART_RECEIVED, 5, 13);
			pcRS232->HostSend(auiExpected, TEST_UART_RECEIVED);
			bSentRS232 = true;
		}
		if (!bSentTTL && (pcTTL->GetBaudRate() == 9600) && ((pcTTL->GetLineControl() & 0x3F) == 0x1A))
		{
			TestKernalUARTPattern(auiBuffer, TEST_UART_ECHOES, 0x41, 1);
			pcTTL->HostSend(auiBuffer, TEST_UART_ECHOES);
			bSentTTL = true;
		}
		cHCP65.UpdateInterrupts();

		TestKernalReadStatus(puiRAM, uiStatus, &sStatus);
		if (getenv("TEST_HCP65_VERBOSE"))
		{
			printf("uart run %d: state %d, exit %d, process $%02X, PC $%06X, RS232 %d in %d to send, TTL %d in\n", i, sStatus.uiState, sStatus.uiExitCode, cHCP65.GetProcessID(), cHCP65.GetMPU()->GetProgramAddress(), (int)acFromRS232.NumElements(), (int)pcRS232->NumHostToSend(), (int)acFromTTL.NumElements());
			fflush(stdout);
		}
		if (TestKernalIsDone(&sStatus) || cHCP65.IsStopped())
		{
			break;
		}
	}

	//uarttest.exe did what UARTTest.cpp checks.
	AssertFalse(cHCP65.IsStopped());
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);

	//The driver was loaded from the card for the UART Board, after the kernal.
	AssertInt((1 << TEST_HCP65_SD_SOCKET) | (1 << TEST_HCP65_UART_SOCKET) | (1 << TEST_HCP65_MEMORY_SOCKET) | (1 << TEST_HCP65_PRIVATE_SOCKET), sStatus.uiDevices);

	//The private board was given the top window, 3, and the Memory Board window 1; none of the private board's memory
	//is main memory, and nothing was put in it.
	AssertInt(1, cHCP65.GetMemoryChannel()->GetSocketWindow(TEST_HCP65_SOCKET_V));
	AssertInt(3, cHCP65.GetMemoryChannel()->GetSocketWindow(TEST_HCP65_SOCKET_X));
	AssertInt(64, sStatus.uiMainBanks);
	AssertInt(2 * HCP65_MEMORY_CHIP_SIZE, pcPrivate->FirstChanged(HCP65_DEBUG_FILL_BYTE));
	AssertInt(0, sStatus.uiBadDevices);
	AssertInt(0, sStatus.uiDriverError);
	AssertInt(1 << TEST_HCP65_UART_SOCKET, sStatus.uiLoadedDrivers);
	AssertSize(1, pcPort->NumDrivers());
	AssertString(TEST_HCP65_UART_DRIVER_PATH, pcPort->GetDriver(0)->szName);
	AssertInt(TEST_HCP65_UART_SOCKET, pcPort->GetDriver(0)->uiSlot);

	//The processes: uarttest.exe ($FF) ran itself as the child ($FE), which exited 0.
	AssertTrue(pcPort->TakeEvent(&eEvent, &sProcess));
	AssertInt(DPE_Started, eEvent);
	AssertInt(0xFF, sProcess.uiProcess);
	AssertTrue(pcPort->TakeEvent(&eEvent, &sProcess));
	AssertInt(DPE_Started, eEvent);
	AssertInt(0xFE, sProcess.uiProcess);
	AssertString(TEST_HCP65_UART_PROGRAM_PATH, sProcess.szName);
	AssertTrue(pcPort->TakeEvent(&eEvent, &sProcess));
	AssertInt(DPE_Ended, eEvent);
	AssertInt(0xFE, sProcess.uiProcess);
	AssertInt(0, sProcess.iExitCode);
	AssertTrue(pcPort->TakeEvent(&eEvent, &sProcess));
	AssertInt(DPE_Ended, eEvent);
	AssertInt(0xFF, sProcess.uiProcess);
	AssertFalse(pcPort->TakeEvent(&eEvent, &sProcess));

	//The RS232 far end got "CHILD" (sent before the kernal closed the child's port) then the first pattern, and sent all
	//of the second, held off by RTS on the way.  Nothing was lost on either port.
	AssertTrue(bSentRS232);
	AssertTrue(pcRS232->NumHoldOffs() > 0);
	AssertSize(0, pcRS232->NumHostToSend());
	AssertSize(5 + TEST_UART_SENT, acFromRS232.NumElements());
	if (acFromRS232.NumElements() == 5 + TEST_UART_SENT)
	{
		AssertTrue(memcmp(acFromRS232.GetData(), "CHILD", 5) == 0);
		TestKernalUARTPattern(auiExpected, TEST_UART_SENT, 3, 7);
		AssertTrue(memcmp(acFromRS232.GetData() + 5, auiExpected, TEST_UART_SENT) == 0);
	}
	AssertLong(0, (int64)pcRS232->NumOverruns());

	//The TTL far end got its 50 bytes back xor $20 ("LOOP" stayed in the UART).
	AssertTrue(bSentTTL);
	AssertSize(0, pcTTL->NumHostToSend());
	AssertSize(TEST_UART_ECHOES, acFromTTL.NumElements());
	if (acFromTTL.NumElements() == TEST_UART_ECHOES)
	{
		for (i = 0; i < TEST_UART_ECHOES; i++)
		{
			auiExpected[i] = (uint8)((0x41 + i) ^ 0x20);
		}
		AssertTrue(memcmp(acFromTTL.GetData(), auiExpected, TEST_UART_ECHOES) == 0);
	}
	AssertLong(0, (int64)pcTTL->NumOverruns());

	//Closed, the ports are back at reset: outputs off, 115200.
	AssertFalse(pcRS232->IsRTSOn());
	AssertFalse(pcRS232->IsDTROn());
	AssertInt(115200, pcTTL->GetBaudRate());

	acFromTTL.Kill();
	acFromRS232.Kill();
	pcSDCard->RemoveCard(TEST_HCP65_CARD_SOCKET);
	cHCP65.Kill();
	cMainboard.Kill();
}

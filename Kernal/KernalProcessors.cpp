#include <string.h>
#include "BaseLib/FatFile.h"
#include "BaseLib/GlobalMemory.h"
#include "BaseLib/TrueMallocator.h"
#include "KernalInterrupts.h"
#include "KernalDriver.h"
#include "KernalProcess.h"
#include "KernalMemory.h"
#include "Kernal.h"
#include "KernalStartUp.h"
#include "KernalProcessors.h"


#define KERNAL_PROCESSOR_FULL_ADDRESS	(KERNAL_REGISTERS + (uint32)KERNAL_PROCESSOR_DEVICE_SLOT * KERNAL_SMALL_SLOT_SIZE)	//32 bit: int is 16.
#define KERNAL_PROCESSOR_FULL			((volatile uint8*)KERNAL_PROCESSOR_FULL_ADDRESS)
#define KERNAL_PROCESSOR_NO_MPU3		0x04		//The resets' D2: MPU3 isn't fitted, so it stays held.
#define KERNAL_PAUSE_PULSE_POLLS		0x100		//MPU0 sends a pause's NMI again after this many looks (it may have merged).
#define KERNAL_REQUEST_POLLS			64			//MPU0's device 7 handler waits this long for the requests to drop.
#define KERNAL_CHECK_TICKS				256			//MPU0's check of the messages waits a second for each answer.
#define KERNAL_CHECK_TAG				0x5A00
#define KERNAL_DEVICE_INTERRUPTS		((volatile uint8*)KERNAL_REGISTERS)	//D1-D7: devices 1-7, 0 = interrupting.
#define KERNAL_CHECK_READ				512			//A block from the card.

//KernalCopy.asm's copies.
void	KernalMainCopyNow(uint8* puiDest, const uint8* puiSource, uint16 uiCount, uint16 uiTransparent);
void	KernalMainScaledCopyNow(uint8* puiDest, const uint8* puiSource, uint16 uiStart, uint16 uiCount, uint16 uiTransparent);
void	KernalMainScaledRowsNow(SKernalScaledRows* psRows);


volatile uint8			gbKernalSignalled;
uint8					guiKernalRaised;
static SKernalShared*	gpsKernalShared;		//NULL until MPU0 makes it; a satellite reads it from the boot block.
static volatile uint8	gbKernalBusy;			//A satellite: KERNAL_MESSAGE_BUSY asked it to write main memory.
static uint8			guiKernalPausedOnce;	//MPU0: the Full Device's bits of the satellites that have paused.
static uint16			guiKernalForwardTag;	//A satellite: its last forwarded call's.
static bool				gbKernalServing;		//MPU0: in KernalServeMessages.
void					(*gfKernalServeMessages)(void);
#define KERNAL_CHECK_PATH				32			//The check's forwarded calls' main memory: the path here,
#define KERNAL_CHECK_BYTES				64			//the bytes read here,
#define KERNAL_CHECK_COUNT				16			//this many of OS.SYS's first.
#define KERNAL_CHECK_CALL_SIZE			(KERNAL_CHECK_BYTES + KERNAL_CHECK_COUNT)

static void	KernalSatelliteMessage(SKernalMessage* psMessage);
static void	KernalCheckMessages(void);


//////////////////////////////////////////////////////////////////////////
//
// Whether MPU0 is on Mainboard Full (Q20): its device 7, the Processor
// Full Device, has no device ROM, so its resets register is probed.  After
// a reset it holds MPU1 to MPU3 ($07), and a write of $07 reads back; an
// empty slot (the Small Mainboard's) reads $FF.  Device 7 is left enabled
// on Mainboard Full: putting the device back in reset would hold MPU1 and
// MPU2 again.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalIsMainboardFull(void)
{
	KernalEnableDevice(KERNAL_PROCESSOR_DEVICE_SLOT);
	if (KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] == KERNAL_PROCESSOR_ALL_HELD)
	{
		KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] = KERNAL_PROCESSOR_ALL_HELD;
		if (KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] == KERNAL_PROCESSOR_ALL_HELD)
		{
			return true;
		}
	}
	KernalDisableDevice(KERNAL_PROCESSOR_DEVICE_SLOT);
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Reads the file szFile, all of it, as psBlock's part uiPart, at uiOffset
// from the block's start and run at uiAddress, if it is no bigger than
// uiMaxSize and fits in the block.  The offset of the byte after it, 0 if
// it couldn't be read.
//
//////////////////////////////////////////////////////////////////////////
static uint32 KernalReadBootPart(SKernalBootBlock* psBlock, uint16 uiPart, const char* szFile, uint32 uiAddress, uint32 uiOffset, uint32 uiMaxSize)
{
	SKernalBootPart*	psPart;
	CFatFile			cFile;
	uint32				uiSize;
	lsize				uiRead;
	bool				bRead;

	cFile.Init(&gcKernalVolume);
	if (cFile.Open(szFile, FAT_FILE_ACCESS_READ) != FAT_SUCCESS)
	{
		return 0;
	}
	uiSize = cFile.Size();
	if ((uiSize == 0) || (uiSize > uiMaxSize) || (uiOffset + uiSize > ((uint32)KERNAL_BOOT_BLOCK_BANKS << 16)))
	{
		cFile.Close();
		return 0;
	}
	uiRead = 0;
	bRead = (cFile.Read((uint8*)psBlock + uiOffset, uiSize, &uiRead) == FAT_SUCCESS) && (uiRead == uiSize);
	cFile.Close();
	if (!bRead)
	{
		return 0;
	}
	psPart = &psBlock->asParts[uiPart];
	psPart->uiAddress = uiAddress;
	psPart->uiOffset = uiOffset;
	psPart->uiSize = uiSize;
	return uiOffset + uiSize;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: an NMI to each satellite in uiBits (the Full Device's, bit n - 1
// MPUn's), their Break 2, latched on the falling edge.
//
//////////////////////////////////////////////////////////////////////////
static void KernalPulse(uint8 uiBits)
{
	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_NMIS] = uiBits;
	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_NMIS] = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The Full Device's bits of the satellites that are up.
//
//////////////////////////////////////////////////////////////////////////
static uint8 KernalSatellitesUp(void)
{
	return (uint8)((gsKernalStatus.uiProcessors >> 1) & KERNAL_PROCESSOR_SATELLITES);
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0's device 7 interrupt, trusted (it reads main memory only while the
// bus is free): a satellite raised its request.  Notes the raises it has
// seen, signals itself and every satellite (passing the signal on, and the
// NMI lets the requests drop), and waits a little for them to drop; one
// still up interrupts again.
//
//////////////////////////////////////////////////////////////////////////
static void KernalRequestInterrupt(void* pvContext)
{
	uint8	uiRequests;
	uint16	uiPolls;

	uiRequests = (uint8)(KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_REQUESTS] & KERNAL_PROCESSOR_SATELLITES);
	if (!gbKernalMainBusBusy)
	{
		if (uiRequests & 0x01)
		{
			gpsKernalShared->auiSeen[1] = gpsKernalShared->auiRaised[1];
		}
		if (uiRequests & 0x02)
		{
			gpsKernalShared->auiSeen[2] = gpsKernalShared->auiRaised[2];
		}
	}
	gbKernalSignalled = 1;
	KernalPulse(KernalSatellitesUp());
	for (uiPolls = 0; uiPolls < KERNAL_REQUEST_POLLS; uiPolls++)
	{
		if ((KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_REQUESTS] & uiRequests) == 0)
		{
			break;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite's device 7 interrupt, trusted: MPU0 holds the line while it
// pauses this processor.  The pause is the NMI's (Start.asm); this waits
// for the line to be let go.
//
//////////////////////////////////////////////////////////////////////////
static void KernalPauseInterrupt(void* pvContext)
{
	while ((*KERNAL_DEVICE_INTERRUPTS & (1 << KERNAL_PROCESSOR_DEVICE_SLOT)) == 0)
	{
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite: its NMI pages' pointers to its own pause and seen bytes in
// the shared area.
//
//////////////////////////////////////////////////////////////////////////
static void KernalSetNmiPointers(void)
{
	uint8*	puiSlot;
	uint8	uiProcessor;
	uint16	i;

	uiProcessor = KernalProcessorNumber();
	for (i = 0; i < KERNAL_NMI_SLOTS; i++)
	{
		puiSlot = (uint8*)(KERNAL_NMI_PAGE + i * KERNAL_NMI_SLOT_SIZE);
		*(volatile uint8**)(puiSlot + KERNAL_NMI_SLOT_PAUSED) = &gpsKernalShared->auiPaused[uiProcessor];
		*(volatile uint8**)(puiSlot + KERNAL_NMI_SLOT_SEEN) = &gpsKernalShared->auiSeen[uiProcessor];
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Sends psMessage to processor uiTo: it goes in this processor's queue to
// it, and it is signalled (MPU0's NMI, or a satellite's request, which
// MPU0 passes on).  False if there is no such processor or its queue is
// full.
//
//////////////////////////////////////////////////////////////////////////
bool KernalSendMessage(uint8 uiTo, SKernalMessage* psMessage)
{
	SKernalMessageQueue*	psQueue;
	uint8					uiFrom;
	uint8					uiWrite;

	uiFrom = KernalProcessorNumber();
	if ((gpsKernalShared == NULL) || (uiTo >= KERNAL_MAX_PROCESSORS) || (uiTo == uiFrom))
	{
		return false;
	}
	if ((uiFrom == 0) && ((gsKernalStatus.uiProcessors & (1 << uiTo)) == 0))
	{
		return false;
	}
	psQueue = &gpsKernalShared->aasQueues[uiFrom][uiTo];
	uiWrite = psQueue->uiWrite;
	if ((uint8)(uiWrite - psQueue->uiRead) >= KERNAL_MESSAGE_QUEUE_LENGTH)
	{
		return false;
	}
	psMessage->uiFrom = uiFrom;
	memcpy(&psQueue->asMessages[uiWrite & (KERNAL_MESSAGE_QUEUE_LENGTH - 1)], psMessage, sizeof(SKernalMessage));
	psQueue->uiWrite = (uint8)(uiWrite + 1);
	if (uiFrom == 0)
	{
		KernalPulse((uint8)(1 << (uiTo - 1)));
	}
	else
	{
		guiKernalRaised++;
		gpsKernalShared->auiRaised[uiFrom] = guiKernalRaised;
		KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_SMALL_REQUEST] = 1;
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Takes the next message processor uiFrom sent this one into psMessage.
// False if there is none.
//
//////////////////////////////////////////////////////////////////////////
bool KernalReceiveMessage(uint8 uiFrom, SKernalMessage* psMessage)
{
	SKernalMessageQueue*	psQueue;
	uint8					uiTo;
	uint8					uiRead;

	uiTo = KernalProcessorNumber();
	if ((gpsKernalShared == NULL) || (uiFrom >= KERNAL_MAX_PROCESSORS) || (uiFrom == uiTo))
	{
		return false;
	}
	psQueue = &gpsKernalShared->aasQueues[uiFrom][uiTo];
	uiRead = psQueue->uiRead;
	if (uiRead == psQueue->uiWrite)
	{
		return false;
	}
	memcpy(psMessage, &psQueue->asMessages[uiRead & (KERNAL_MESSAGE_QUEUE_LENGTH - 1)], sizeof(SKernalMessage));
	psQueue->uiRead = (uint8)(uiRead + 1);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: the satellites in uiBits stopped answering, so they are held in
// reset and left out (C8).
//
//////////////////////////////////////////////////////////////////////////
static void KernalLoseSatellites(uint8 uiBits)
{
	gsKernalStatus.uiProcessors &= (uint16)~((uint16)uiBits << 1);
	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_IRQS] = KernalSatellitesUp() & KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_IRQS];
	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] = (uint8)(KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] | uiBits);
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0's bits of the satellites whose auiPaused is uiPaused.
//
//////////////////////////////////////////////////////////////////////////
static uint8 KernalSatellitesPaused(uint8 uiPaused)
{
	uint8	uiBits;

	uiBits = 0;
	if (gpsKernalShared->auiPaused[1] == uiPaused)
	{
		uiBits |= 0x01;
	}
	if (gpsKernalShared->auiPaused[2] == uiPaused)
	{
		uiBits |= 0x02;
	}
	return uiBits;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, in kernel mode with interrupts disabled, before its SD Card
// Board's or Blitter Board's copy takes the main memory bus (Q23): holds
// each satellite's device 7 interrupt line, sends it an NMI and waits for
// it to say it is paused (again if the NMI merged with another).  A
// satellite that doesn't in KERNAL_PAUSE_TICKS is lost.  Nothing on the
// Small Mainboard.
//
//////////////////////////////////////////////////////////////////////////
void KernalPauseSatellites(void)
{
	uint8	uiUp;
	uint8	uiPaused;
	uint16	uiStart;
	uint16	uiPolls;

	uiUp = KernalSatellitesUp();
	if ((uiUp == 0) || (gpsKernalShared == NULL))
	{
		return;
	}

	uiStart = (uint16)guiKernalTicks;
	while ((KernalSatellitesPaused(0) & uiUp) != uiUp)
	{
		if ((uint16)((uint16)guiKernalTicks - uiStart) >= KERNAL_PAUSE_TICKS)
		{
			KernalLoseSatellites((uint8)(uiUp & ~KernalSatellitesPaused(0)));
			uiUp = KernalSatellitesUp();
			break;
		}
	}

	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_IRQS] = uiUp;
	KernalPulse(uiUp);
	uiStart = (uint16)guiKernalTicks;
	uiPolls = 0;
	for (;;)
	{
		uiPaused = (uint8)(KernalSatellitesPaused(1) & uiUp);
		if (uiPaused == uiUp)
		{
			break;
		}
		uiPolls++;
		if (uiPolls == KERNAL_PAUSE_PULSE_POLLS)
		{
			uiPolls = 0;
			KernalPulse((uint8)(uiUp & ~uiPaused));
		}
		if ((uint16)((uint16)guiKernalTicks - uiStart) >= KERNAL_PAUSE_TICKS)
		{
			KernalLoseSatellites((uint8)(uiUp & ~uiPaused));
			break;
		}
	}
	guiKernalPausedOnce |= KernalSatellitesUp();
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, once its copy is done: lets the satellites' device 7 interrupt
// line go, and they carry on.
//
//////////////////////////////////////////////////////////////////////////
void KernalResumeSatellites(void)
{
	if (KernalSatellitesUp() != 0)
	{
		KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_IRQS] = 0;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// KernalDriver.h's copies in main memory: a Blitter Board's or Graphics
// Board's copy has the main memory bus, so the satellites are paused
// around it (a copy the processor makes, with no Blitter Board, isn't).
//
//////////////////////////////////////////////////////////////////////////
void KernalMainCopy(uint8* puiDest, const uint8* puiSource, uint16 uiCount, uint16 uiTransparent)
{
	if (gpuiKernalBlitter == NULL)
	{
		KernalMainCopyNow(puiDest, puiSource, uiCount, uiTransparent);
		return;
	}
	KernalPauseSatellites();
	KernalMainCopyNow(puiDest, puiSource, uiCount, uiTransparent);
	KernalResumeSatellites();
}


void KernalMainScaledCopy(uint8* puiDest, const uint8* puiSource, uint16 uiStart, uint16 uiCount, uint16 uiTransparent)
{
	KernalPauseSatellites();
	KernalMainScaledCopyNow(puiDest, puiSource, uiStart, uiCount, uiTransparent);
	KernalResumeSatellites();
}


void KernalMainScaledRows(SKernalScaledRows* psRows)
{
	KernalPauseSatellites();
	KernalMainScaledRowsNow(psRows);
	KernalResumeSatellites();
}


//////////////////////////////////////////////////////////////////////////
//
// A 32 bit value at puiDest, low byte first, as the calls read them.
//
//////////////////////////////////////////////////////////////////////////
static void KernalPutLong(uint8* puiDest, uint32 uiValue)
{
	puiDest[0] = (uint8)uiValue;
	puiDest[1] = (uint8)(uiValue >> 8);
	puiDest[2] = (uint8)(uiValue >> 16);
	puiDest[3] = (uint8)(uiValue >> 24);
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: runs satellite uiFrom's forwarded call (its SKernalForwardedCall)
// and answers it.
//
//////////////////////////////////////////////////////////////////////////
static void KernalServeCall(uint8 uiFrom, uint16 uiTag)
{
	SKernalForwardedCall*	psCall;
	SKernalCall				sRegisters;
	SKernalMessage			sAnswer;
	bool					bRan;

	psCall = &gpsKernalShared->asCalls[uiFrom];
	memset(&sRegisters, 0, sizeof(SKernalCall));
	sRegisters.uiA = psCall->uiA;
	sRegisters.uiX = psCall->uiX;
	sRegisters.uiY = psCall->uiY;
	bRan = KernalRunForwardedCall((uint8)(KERNAL_FORWARD_PROCESS_ID + uiFrom), psCall->uiCall, psCall->auiPage, &sRegisters);
	psCall->uiA = sRegisters.uiA;
	psCall->uiX = sRegisters.uiX;
	psCall->uiY = sRegisters.uiY;

	memset(&sAnswer, 0, sizeof(SKernalMessage));
	sAnswer.uiType = KERNAL_MESSAGE_CALL_DONE;
	sAnswer.uiTag = uiTag;
	sAnswer.auiData[0] = bRan ? 1 : 0;
	KernalSendMessage(uiFrom, &sAnswer);
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: a message a satellite sent it outside a check.
//
//////////////////////////////////////////////////////////////////////////
static void KernalServeMessage(uint8 uiFrom, SKernalMessage* psMessage)
{
	if (psMessage->uiType == KERNAL_MESSAGE_CALL)
	{
		KernalServeCall(uiFrom, psMessage->uiTag);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, from its scheduler (while it waits, and when an interrupt or a
// tick comes from user mode), in kernel mode with nothing on the file
// stack: serves what the satellites have sent.  Not nested in itself.
//
//////////////////////////////////////////////////////////////////////////
void KernalServeMessages(void)
{
	SKernalMessage	sMessage;
	uint8			uiFrom;

	if ((gpsKernalShared == NULL) || gbKernalServing || (KernalProcessorNumber() != 0))
	{
		return;
	}
	gbKernalServing = true;
	gbKernalSignalled = 0;
	for (uiFrom = 1; uiFrom < KERNAL_MAX_PROCESSORS; uiFrom++)
	{
		while (KernalReceiveMessage(uiFrom, &sMessage))
		{
			KernalServeMessage(uiFrom, &sMessage);
		}
	}
	gbKernalServing = false;
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite: call uiCall as the process whose remap page is puiPage
// would, with A, X and Y, run by MPU0 (C4).  Waits for the answer,
// answering other messages meanwhile, up to KERNAL_FORWARD_TICKS.  The
// registers the call left come back in puiA, puiX and puiY.  False if it
// wasn't run.
//
//////////////////////////////////////////////////////////////////////////
bool KernalForwardCall(uint8 uiCall, const uint8* puiPage, uint16* puiA, uint16* puiX, uint16* puiY)
{
	SKernalForwardedCall*	psCall;
	SKernalMessage			sMessage;
	uint16					uiStart;
	uint8					uiProcessor;
	uint8					uiFrom;

	uiProcessor = KernalProcessorNumber();
	if ((gpsKernalShared == NULL) || (uiProcessor == 0))
	{
		return false;
	}
	psCall = &gpsKernalShared->asCalls[uiProcessor];
	memcpy(psCall->auiPage, puiPage, sizeof(psCall->auiPage));
	psCall->uiA = *puiA;
	psCall->uiX = *puiX;
	psCall->uiY = *puiY;
	psCall->uiCall = uiCall;

	guiKernalForwardTag++;
	memset(&sMessage, 0, sizeof(SKernalMessage));
	sMessage.uiType = KERNAL_MESSAGE_CALL;
	sMessage.uiTag = guiKernalForwardTag;
	if (!KernalSendMessage(0, &sMessage))
	{
		return false;
	}

	uiStart = (uint16)guiKernalTicks;
	while ((uint16)((uint16)guiKernalTicks - uiStart) < KERNAL_FORWARD_TICKS)
	{
		gbKernalSignalled = 0;
		for (uiFrom = 0; uiFrom < KERNAL_MAX_PROCESSORS; uiFrom++)
		{
			while (KernalReceiveMessage(uiFrom, &sMessage))
			{
				if ((uiFrom == 0) && (sMessage.uiType == KERNAL_MESSAGE_CALL_DONE) && (sMessage.uiTag == guiKernalForwardTag))
				{
					*puiA = psCall->uiA;
					*puiX = psCall->uiX;
					*puiY = psCall->uiY;
					return sMessage.auiData[0] != 0;
				}
				KernalSatelliteMessage(&sMessage);
			}
		}
		if (!gbKernalSignalled)
		{
			KernalWaitForInterrupt();
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite's kernal calling a file call through MPU0: its arguments at
// puiArguments and every buffer and string they name in main memory.  The
// page maps main memory's banks to themselves and the call's bank 0 to
// the arguments' bank.  A and X come back.
//
//////////////////////////////////////////////////////////////////////////
bool KernalForwardKernalCall(uint8 uiCall, uint8* puiArguments, uint16* puiA, uint16* puiX)
{
	uint8	auiPage[256];
	uint16	uiY;
	uint16	i;

	for (i = 0; i < 256; i++)
	{
		auiPage[i] = (i >= KERNAL_MAIN_MEMORY_BANK) ? (uint8)i : (uint8)0;
	}
	auiPage[0] = (uint8)((uint32)puiArguments >> 16);
	*puiA = (uint16)(uint32)puiArguments;
	*puiX = 0;
	uiY = 0;
	return KernalForwardCall(uiCall, auiPage, puiA, puiX, &uiY);
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite, for MPU0's check: OS.SYS's size and first bytes through
// forwarded calls, in the main memory at puiBuffer.  Answers with
// KERNAL_MESSAGE_CHECK_CALLED.
//
//////////////////////////////////////////////////////////////////////////
static void KernalCheckCall(uint8* puiBuffer, uint16 uiTag)
{
	SKernalMessage	sAnswer;
	uint16			uiA;
	uint16			uiX;
	bool			bRan;

	strcpy((char*)&puiBuffer[KERNAL_CHECK_PATH], KERNAL_OS_FILE);
	KernalPutLong(puiBuffer, (uint32)&puiBuffer[KERNAL_CHECK_PATH]);
	bRan = KernalForwardKernalCall(KERNAL_CALL_FILE_SIZE, puiBuffer, &uiA, &uiX);

	memset(&sAnswer, 0, sizeof(SKernalMessage));
	sAnswer.uiType = KERNAL_MESSAGE_CHECK_CALLED;
	sAnswer.uiTag = uiTag;
	sAnswer.auiData[1] = (uint8)uiA;
	sAnswer.auiData[2] = (uint8)(uiA >> 8);
	sAnswer.auiData[3] = (uint8)uiX;
	sAnswer.auiData[4] = (uint8)(uiX >> 8);

	KernalPutLong(&puiBuffer[4], 0);
	KernalPutLong(&puiBuffer[8], (uint32)&puiBuffer[KERNAL_CHECK_BYTES]);
	KernalPutLong(&puiBuffer[12], KERNAL_CHECK_COUNT);
	bRan = bRan && KernalForwardKernalCall(KERNAL_CALL_FILE_READ, puiBuffer, &uiA, &uiX) && (uiA == KERNAL_PROCESS_NONE);
	sAnswer.auiData[0] = bRan ? 1 : 0;
	KernalSendMessage(0, &sAnswer);
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite's answer to a message from another kernal.
//
//////////////////////////////////////////////////////////////////////////
static void KernalSatelliteMessage(SKernalMessage* psMessage)
{
	SKernalMessage	sAnswer;
	uint8			uiFrom;

	uiFrom = psMessage->uiFrom;
	memset(&sAnswer, 0, sizeof(SKernalMessage));
	sAnswer.uiTag = psMessage->uiTag;
	switch (psMessage->uiType)
	{
	case KERNAL_MESSAGE_PING:
		sAnswer.uiType = KERNAL_MESSAGE_PONG;
		KernalSendMessage(uiFrom, &sAnswer);
		break;
	case KERNAL_MESSAGE_PING_OTHER:
		sAnswer.uiType = KERNAL_MESSAGE_PING;
		KernalSendMessage(psMessage->auiData[0], &sAnswer);
		break;
	case KERNAL_MESSAGE_PONG:
		if (uiFrom != 0)
		{
			sAnswer.uiType = KERNAL_MESSAGE_OTHER_ANSWERED;
			sAnswer.auiData[0] = uiFrom;
			KernalSendMessage(0, &sAnswer);
		}
		break;
	case KERNAL_MESSAGE_BUSY:
		gbKernalBusy = psMessage->auiData[0];
		break;
	case KERNAL_MESSAGE_CHECK_CALL:
		KernalCheckCall((uint8*)((uint32)psMessage->auiData[0] | ((uint32)psMessage->auiData[1] << 8) | ((uint32)psMessage->auiData[2] << 16)), psMessage->uiTag);
		break;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite's kernal once it is up: answers the messages it is sent,
// looking at its queues whenever it wakes (a signal, or a tick, so a lost
// signal costs a tick), and writes main memory without waiting while it
// is busy.  Doesn't return.
//
//////////////////////////////////////////////////////////////////////////
static void KernalSatelliteRun(void)
{
	SKernalMessage	sMessage;
	uint8			uiProcessor;
	uint8			uiFrom;

	uiProcessor = KernalProcessorNumber();
	for (;;)
	{
		gbKernalSignalled = 0;
		for (uiFrom = 0; uiFrom < KERNAL_MAX_PROCESSORS; uiFrom++)
		{
			while (KernalReceiveMessage(uiFrom, &sMessage))
			{
				KernalSatelliteMessage(&sMessage);
			}
		}
		if (gbKernalBusy && gpsKernalShared)
		{
			gpsKernalShared->auiBusy[uiProcessor]++;
		}
		else if (!gbKernalSignalled)
		{
			KernalWaitForInterrupt();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: whether its queue from uiFrom has a message of uiType with uiTag
// (others are served, or dropped), waiting up to KERNAL_CHECK_TICKS.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalAwaitMessage(uint8 uiFrom, uint8 uiType, uint16 uiTag, SKernalMessage* psMessage)
{
	uint16	uiStart;

	uiStart = (uint16)guiKernalTicks;
	while ((uint16)((uint16)guiKernalTicks - uiStart) < KERNAL_CHECK_TICKS)
	{
		gbKernalSignalled = 0;
		while (KernalReceiveMessage(uiFrom, psMessage))
		{
			if ((psMessage->uiType == uiType) && (psMessage->uiTag == uiTag))
			{
				return true;
			}
			KernalServeMessage(uiFrom, psMessage);
		}
		if (!gbKernalSignalled)
		{
			KernalWaitForInterrupt();
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0's check of the forwarded calls (C4): each satellite reads OS.SYS's
// size and first bytes through MPU0, into puiBuffer, which must match
// what MPU0 finds itself (its size on the card, its first bytes as they
// were loaded at KERNAL_OS_ADDRESS).
//
//////////////////////////////////////////////////////////////////////////
static void KernalCheckCalls(uint8* puiBuffer)
{
	SKernalMessage	sMessage;
	CFatFile		cFile;
	uint32			uiSize;
	uint32			uiFound;
	uint8			i;

	uiSize = 0;
	cFile.Init(&gcKernalVolume);
	if (cFile.Open(KERNAL_OS_FILE, FAT_FILE_ACCESS_READ) == FAT_SUCCESS)
	{
		uiSize = cFile.Size();
		cFile.Close();
	}
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		memset(puiBuffer, 0, KERNAL_CHECK_CALL_SIZE);
		memset(&sMessage, 0, sizeof(SKernalMessage));
		sMessage.uiType = KERNAL_MESSAGE_CHECK_CALL;
		sMessage.uiTag = KERNAL_CHECK_TAG + i;
		KernalPutLong(sMessage.auiData, (uint32)puiBuffer);
		if (KernalSendMessage(i, &sMessage) && KernalAwaitMessage(i, KERNAL_MESSAGE_CHECK_CALLED, KERNAL_CHECK_TAG + i, &sMessage))
		{
			uiFound = (uint32)sMessage.auiData[1] | ((uint32)sMessage.auiData[2] << 8) | ((uint32)sMessage.auiData[3] << 16) | ((uint32)sMessage.auiData[4] << 24);
			if (sMessage.auiData[0] && (uiSize != 0) && (uiFound == uiSize) &&
				(memcmp(&puiBuffer[KERNAL_CHECK_BYTES], (const void*)KERNAL_OS_ADDRESS, KERNAL_CHECK_COUNT) == 0))
			{
				gsKernalStatus.uiMessages |= (uint16)(KERNAL_MESSAGES_CALLED << i);
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, once the satellites are up: checks the messages and the pause
// (C3, Q23) and says what it found in the status's uiMessages.  Each
// satellite is pinged; MPU1 pings MPU2 through MPU0; then the satellites
// write main memory without stopping while MPU0 reads from the card, which
// pauses them around each block.  KERNAL_MESSAGES_PAUSED is set for one
// that paused and was writing before and after.  Each satellite also
// reads OS.SYS's size and first bytes through forwarded calls
// (KernalCheckCalls).
//
//////////////////////////////////////////////////////////////////////////
static void KernalCheckMessages(void)
{
	SKernalMessage	sMessage;
	CFatFile		cFile;
	uint8*			puiBuffer;
	lsize			uiRead;
	uint16			auiBusy[KERNAL_MAX_PROCESSORS];
	uint16			uiStart;
	uint8			uiUp;
	uint8			i;

	gsKernalStatus.uiMessages = 0;
	memset(&sMessage, 0, sizeof(SKernalMessage));
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		sMessage.uiType = KERNAL_MESSAGE_PING;
		sMessage.uiTag = KERNAL_CHECK_TAG + i;
		if (KernalSendMessage(i, &sMessage) && KernalAwaitMessage(i, KERNAL_MESSAGE_PONG, KERNAL_CHECK_TAG + i, &sMessage))
		{
			gsKernalStatus.uiMessages |= (uint16)(KERNAL_MESSAGES_PONG << i);
		}
	}
	if ((gsKernalStatus.uiMessages & (KERNAL_MESSAGES_PONG << 1)) && (gsKernalStatus.uiMessages & (KERNAL_MESSAGES_PONG << 2)))
	{
		memset(&sMessage, 0, sizeof(SKernalMessage));
		sMessage.uiType = KERNAL_MESSAGE_PING_OTHER;
		sMessage.uiTag = KERNAL_CHECK_TAG;
		sMessage.auiData[0] = 2;
		if (KernalSendMessage(1, &sMessage) && KernalAwaitMessage(1, KERNAL_MESSAGE_OTHER_ANSWERED, KERNAL_CHECK_TAG, &sMessage) && (sMessage.auiData[0] == 2))
		{
			gsKernalStatus.uiMessages |= KERNAL_MESSAGES_RELAYED;
		}
	}

	puiBuffer = (uint8*)KernalMainMalloc(KERNAL_CHECK_READ, true);
	if (puiBuffer == NULL)
	{
		return;
	}
	KernalCheckCalls(puiBuffer);
	uiUp = KernalSatellitesUp();
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		memset(&sMessage, 0, sizeof(SKernalMessage));
		sMessage.uiType = KERNAL_MESSAGE_BUSY;
		sMessage.auiData[0] = 1;
		KernalSendMessage(i, &sMessage);
	}
	uiStart = (uint16)guiKernalTicks;
	while ((uint16)((uint16)guiKernalTicks - uiStart) < 2)
	{
		KernalWaitForInterrupt();
	}
	guiKernalPausedOnce = 0;
	for (i = 0; i < KERNAL_MAX_PROCESSORS; i++)
	{
		auiBusy[i] = gpsKernalShared->auiBusy[i];
	}

	cFile.Init(&gcKernalVolume);
	if (cFile.Open(KERNAL_OS_FILE, FAT_FILE_ACCESS_READ) == FAT_SUCCESS)
	{
		cFile.Read(puiBuffer, KERNAL_CHECK_READ, &uiRead);
		cFile.Close();
	}

	uiStart = (uint16)guiKernalTicks;
	while ((uint16)((uint16)guiKernalTicks - uiStart) < 2)
	{
		KernalWaitForInterrupt();
	}
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		if ((uiUp & (1 << (i - 1))) && (guiKernalPausedOnce & (1 << (i - 1))) && (gpsKernalShared->auiBusy[i] != auiBusy[i]) && (auiBusy[i] != 0))
		{
			gsKernalStatus.uiMessages |= (uint16)(KERNAL_MESSAGES_PAUSED << i);
		}
		memset(&sMessage, 0, sizeof(SKernalMessage));
		sMessage.uiType = KERNAL_MESSAGE_BUSY;
		KernalSendMessage(i, &sMessage);
	}
	KernalMainFree(puiBuffer);
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, with the card mounted and before the maths tables are loaded
// (KernalProcessors.h): on Mainboard Full, puts OS.SYS and OS2.SYS from
// the card in the boot block at the tables' first bank, releases MPU1 and
// MPU2, and waits up to KERNAL_SATELLITE_TIMEOUT for each to say it is up.
// One that doesn't is held in reset again (it may not be fitted).  The
// status's uiProcessors says which are up; KernalCheckSatellites checks
// them.
//
//////////////////////////////////////////////////////////////////////////
void KernalStartSatellites(void)
{
	SKernalBootBlock*	psBlock;
	uint32				uiOffset;
	uint16				uiStart;
	uint8				uiHeld;
	uint8				i;

	gsKernalStatus.uiProcessors = 1;
	if (!KernalIsMainboardFull())
	{
		return;
	}
	for (i = 1; i < KERNAL_NUM_TABLE_BANKS; i++)
	{
		if (gauiKernalTableBanks[i] != gauiKernalTableBanks[0] + i)
		{
			return;
		}
	}

	psBlock = (SKernalBootBlock*)((uint32)gauiKernalTableBanks[0] << 16);
	psBlock->uiMagic = 0;
	uiOffset = KernalReadBootPart(psBlock, 0, KERNAL_OS_FILE, KERNAL_OS_ADDRESS, KERNAL_BOOT_BLOCK_HEADER, KERNAL_OS_MAX_SIZE);
	if (uiOffset != 0)
	{
		uiOffset = KernalReadBootPart(psBlock, 1, KERNAL_LATE_FILE, KERNAL_LATE_START, uiOffset, KERNAL_LATE_END - KERNAL_LATE_START);
	}
	if (uiOffset == 0)
	{
		return;
	}
	gpsKernalShared = (SKernalShared*)KernalMainMalloc(sizeof(SKernalShared), true);
	if (gpsKernalShared == NULL)
	{
		return;
	}
	memset(gpsKernalShared, 0, sizeof(SKernalShared));
	psBlock->psShared = gpsKernalShared;
	psBlock->uiNumParts = KERNAL_BOOT_BLOCK_PARTS;
	for (i = 0; i < KERNAL_MAX_PROCESSORS; i++)
	{
		psBlock->auiUp[i] = 0;
	}
	psBlock->uiSum = KernalBootBlockSum(psBlock);
	psBlock->uiMagic = KERNAL_BOOT_BLOCK_MAGIC;

	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] = KERNAL_PROCESSOR_NO_MPU3;
	uiStart = (uint16)guiKernalTicks;
	while ((uint16)((uint16)guiKernalTicks - uiStart) < KERNAL_SATELLITE_TIMEOUT)
	{
		if (psBlock->auiUp[1] && psBlock->auiUp[2])
		{
			break;
		}
	}

	uiHeld = KERNAL_PROCESSOR_NO_MPU3;
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		if (psBlock->auiUp[i])
		{
			gsKernalStatus.uiProcessors |= (uint16)(1 << i);
		}
		else
		{
			uiHeld |= (uint8)(1 << (i - 1));
		}
	}
	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] = uiHeld;
	psBlock->uiMagic = 0;
	if (gsKernalStatus.uiProcessors != 1)
	{
		KernalSetInterruptHandler(KERNAL_PROCESSOR_DEVICE_SLOT, KernalRequestInterrupt, NULL, NULL, true);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, from KernalLate (late code, as is everything a forwarded call
// leads to): checks the satellites that are up (KernalCheckMessages) and
// starts serving them.
//
//////////////////////////////////////////////////////////////////////////
void KernalCheckSatellites(void)
{
	if (gsKernalStatus.uiProcessors != 1)
	{
		KernalCheckMessages();
		gfKernalServeMessages = KernalServeMessages;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite's kernal (MPU1 or MPU2), from main: its boot loader copied
// OS.SYS and OS2.SYS from MPU0's boot block.  Finds its own boards and
// starts its NMI timer, says it is up in the boot block and waits for
// work (KernalSatelliteRun).  It has no SD card or main memory of its own
// to set up.  Doesn't return.
//
//////////////////////////////////////////////////////////////////////////
void KernalSatellite(void)
{
	SKernalBootBlock*	psBlock;
	uint16				uiSlot;

	memset(&gsKernalStatus, 0, sizeof(SKernalStatus));
	gsKernalStatus.uiState = KERNAL_STATE_STARTING;
	gcMallocators.InitSystem();
	gcConstructors.Init();

	KernalScanDevices();
	for (uiSlot = 0; uiSlot < KERNAL_NUM_DEVICE_SLOTS; uiSlot++)
	{
		if (gasKernalDevices[uiSlot].uiState == KERNAL_DEVICE_PRESENT)
		{
			gsKernalStatus.uiDevices |= (uint32)1 << uiSlot;
		}
		else if (gasKernalDevices[uiSlot].uiState != KERNAL_DEVICE_NONE)
		{
			gsKernalStatus.uiBadDevices |= (uint32)1 << uiSlot;
		}
	}
	gsKernalStatus.uiState = KERNAL_STATE_DEVICES_SCANNED;

	psBlock = KernalFindBootBlock(false);
	if (psBlock)
	{
		gpsKernalShared = psBlock->psShared;
		KernalSetNmiPointers();
	}
	KernalEnableDevice(KERNAL_PROCESSOR_DEVICE_SLOT);
	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_SMALL_REQUEST] = 0;
	KernalSetInterruptHandler(KERNAL_PROCESSOR_DEVICE_SLOT, KernalPauseInterrupt, NULL, NULL, true);
	KernalInitInterrupts();

	if (psBlock)
	{
		psBlock->auiUp[KernalProcessorNumber()] = 1;
	}
	gsKernalStatus.uiState = KERNAL_STATE_SATELLITE;
	KernalSatelliteRun();
}

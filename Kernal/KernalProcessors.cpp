#include <string.h>
#include "BaseLib/FatFile.h"
#include "BaseLib/GlobalMemory.h"
#include "BaseLib/TrueMallocator.h"
#include "KernalInterrupts.h"
#include "KernalDriver.h"
#include "KernalDriverLoader.h"
#include "KernalProcess.h"
#include "KernalMemory.h"
#include "Kernal.h"
#include "KernalStartUp.h"
#include "KernalVolumes.h"
#include "KernalProcessors.h"
#include "KernalSystemCalls.h"
#include "KernalScheduler.h"
#include "KernalScreen.h"


#define KERNAL_PROCESSOR_FULL_ADDRESS	(KERNAL_REGISTERS + (uint32)KERNAL_PROCESSOR_DEVICE_SLOT * KERNAL_SMALL_SLOT_SIZE)	//32 bit: int is 16.
#define KERNAL_PROCESSOR_FULL			((volatile uint8*)KERNAL_PROCESSOR_FULL_ADDRESS)
#define KERNAL_PROCESSOR_NO_MPU3		0x04		//The resets' D2: MPU3 isn't fitted, so it stays held.
#define KERNAL_REQUEST_POLLS			64			//MPU0's device 7 handler waits this long for the requests to drop.
#define KERNAL_CHECK_TICKS				256			//MPU0's check of the messages waits a second for each answer.
#define KERNAL_LONG_WAITS				10			//And up to ten for a satellite to load a driver or the tables (KernalAskLong).
#define KERNAL_CHECK_TAG				0x5A00
#define KERNAL_CHECK_READ				512			//A block from the card.


volatile uint8			gbKernalSignalled;
uint8					guiKernalRaised;
SKernalShared*			gpsKernalShared;		//NULL until MPU0 makes it; a satellite reads it from the boot block.
static volatile uint8	gbKernalBusy;			//A satellite: KERNAL_MESSAGE_BUSY asked it to write main memory.
static uint16			guiKernalForwardTag;	//Its last forwarded call's.
static bool				gbKernalServing;		//MPU0: in KernalServeMessages.
static volatile uint8	guiKernalCallsPending;	//Bit n: MPUn's forwarded call waits for the forwarding context (Q25),
static uint16			gauiKernalCallTags[KERNAL_MAX_PROCESSORS];	//with its tag,
static volatile uint8	guiKernalEndsFirst;		//and bit n set if ends were waiting when it came (KernalForwardMain).
static volatile uint8	gauiKernalLoads[KERNAL_MAX_PROCESSORS];	//MPU0: each satellite's answer to KERNAL_MESSAGE_ASK_LOAD,
static volatile uint8	guiKernalLoadsIn;		//bit n set once MPUn's has come (KernalPlaceProgram).
static volatile uint16	gauiKernalEndsPending[KERNAL_MAX_PROCESSORS];	//Bit n: MPUm's process KERNAL_PROCESS_BASE_ID + n ended,
																		//its handles here to close (C6).
static uint16			guiKernalAwaitedTag;	//The running process's forwarded call's (KernalForwardCall),
static volatile bool	gbKernalCallAnswered;	//answered,
static uint8			guiKernalCallRan;		//and whether it ran.
static uint16			guiKernalBanksTag;		//The forwarding context's KernalAskDeviceBanks': its tag,
static volatile bool	gbKernalBanksAnswered;	//answered,
static uint16			guiKernalBanksResult;	//and the answer.
static uint32			guiKernalBanksAddress;
static SKernalMessage	gsKernalPendingRun;		//A satellite: the KERNAL_MESSAGE_RUN_PROGRAM its kernal context hasn't
static volatile bool	gbKernalRunPending;		//started yet.
static uint16			gauiKernalRunTags[KERNAL_NUM_PROCESS_PAGES];	//A satellite: MPU0's tag for each of its kernal's processes.
static SKernalRemoteProgram	gasKernalRemotes[KERNAL_MAX_REMOTE_PROGRAMS];	//MPU0: the programs it started on the satellites.
static uint8			guiKernalRemoteStarts;
static const char*		gszKernalRemotePath;	//MPU0: KernalReadRemoteJob's file, the program's arguments,
static const char*		gszKernalRemoteArguments;	//and what it read.
static uint8*			gpuiKernalRemoteBytes;
static uint32			guiKernalRemoteSize;
static uint16			guiKernalRemoteResult;
void					(*gfKernalServeMessages)(void);
#define KERNAL_CHECK_PATH				32			//The check's forwarded calls' main memory: the path here,
#define KERNAL_CHECK_BYTES				64			//the bytes read here,
#define KERNAL_CHECK_COUNT				16			//this many of OS.SYS's first.
#define KERNAL_CHECK_CALL_SIZE			(KERNAL_CHECK_BYTES + KERNAL_CHECK_COUNT)
#define KERNAL_CHECK_LARGE				((uint32)KERNAL_POOL_BANKS * KERNAL_BANK_SIZE)	//A satellite's second allocation (C9).

static void	KernalSatelliteMessage(SKernalMessage* psMessage);
static bool	KernalSatelliteAsk(uint8 uiType, uint8 uiData, uint8 uiAnswer, SKernalMessage* psMessage);
extern "C" KERNAL_NO_INLINE void	KernalCheckMessages(void);
static void	KernalSatelliteLoadDriver(SKernalMessage* psMessage);
static void	KernalSatelliteCheckTables(SKernalMessage* psMessage);
static void	KernalRemoteAnswered(uint8 uiFrom, SKernalMessage* psMessage);
static uint32	KernalGetLong(const uint8* puiSource);
static void	KernalServeCall(uint8 uiFrom, uint16 uiTag);
static void	KernalRemoteProcessEnded(uint8 uiProcessor, uint8 uiProcess);
static void	KernalPassEnd(uint8 uiProcessor, uint8 uiProcess);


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
KERNAL_NO_INLINE static uint32 KernalReadBootPart(SKernalBootBlock* psBlock, uint16 uiPart, const char* szFile, uint32 uiAddress, uint32 uiOffset, uint32 uiMaxSize)
{
	SKernalBootPart*	psPart;
	CFatFile			cFile;
	uint32				uiSize;
	lsize				uiRead;
	bool				bRead;

	if (KernalOpenOn(&cFile, &gcKernalVolume, szFile, FAT_FILE_ACCESS_READ) != FAT_SUCCESS)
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
void KernalPulse(uint8 uiBits)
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
// still up interrupts again.  A root the seldom code is forbidden to
// (HCP65Kernal.vcxproj's SeldomForbidden), so global.
//
//////////////////////////////////////////////////////////////////////////
extern "C" void KernalRequestInterrupt(void* pvContext)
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
// A satellite: its NMI pages' pointers to its own seen byte in the shared
// area.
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
KERNAL_NO_INLINE bool KernalReceiveMessage(uint8 uiFrom, SKernalMessage* psMessage)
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
// MPU0: the satellites in uiBits (the Full Device's) stopped answering, so
// they are held in reset and left out (C8).  Their programs are over: what
// waits for one is told it has no processor, and the forwarding context
// closes what they had here (KernalForwardMain), as the caller may have a
// board's gate.  The main memory they had isn't got back.
//
//////////////////////////////////////////////////////////////////////////
void KernalLoseSatellites(uint8 uiBits)
{
	SKernalRemoteProgram*	psRemote;
	uint16					uiEnds;
	uint8					uiLost;
	uint8					i;

	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] = (uint8)(KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_FULL_RESETS] | uiBits);
	uiLost = (uint8)(uiBits << 1);
	gsKernalStatus.uiProcessors &= (uint16)~(uint16)uiLost;
	for (i = 0; i < KERNAL_MAX_REMOTE_PROGRAMS; i++)
	{
		psRemote = &gasKernalRemotes[i];
		if (!(uiLost & (1 << psRemote->uiProcessor)))
		{
			continue;
		}
		if (psRemote->uiState == KERNAL_REMOTE_STARTING)
		{
			psRemote->uiStarted = KERNAL_PROCESS_NO_PROCESSOR;
			psRemote->uiState = KERNAL_REMOTE_RUNNING;
		}
		else if (psRemote->uiState == KERNAL_REMOTE_RUNNING)
		{
			psRemote->uiResult = KERNAL_PROCESS_NO_PROCESSOR;
			psRemote->uiExitCode = 0;
			psRemote->uiState = KERNAL_REMOTE_ENDED;
		}
	}
	guiKernalCallsPending = (uint8)(guiKernalCallsPending & ~uiLost);
	uiEnds = 0;
	for (i = 0; i < KERNAL_NUM_PROCESS_PAGES; i++)
	{
		if (KernalIsProcessID((uint8)(KERNAL_PROCESS_BASE_ID + i)))
		{
			uiEnds |= (uint16)(1 << i);
		}
	}
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		if (uiLost & (1 << i))
		{
			gauiKernalEndsPending[i] = uiEnds;
		}
	}
	KernalEvent();
}


//////////////////////////////////////////////////////////////////////////
//
// A 32 bit value at puiDest, low byte first, as the calls read them.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalPutLong(uint8* puiDest, uint32 uiValue)
{
	puiDest[0] = (uint8)uiValue;
	puiDest[1] = (uint8)(uiValue >> 8);
	puiDest[2] = (uint8)(uiValue >> 16);
	puiDest[3] = (uint8)(uiValue >> 24);
}


//////////////////////////////////////////////////////////////////////////
//
// The 32 bit value at puiSource, low byte first.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint32 KernalGetLong(const uint8* puiSource)
{
	return (uint32)puiSource[0] | ((uint32)puiSource[1] << 8) | ((uint32)puiSource[2] << 16) | ((uint32)puiSource[3] << 24);
}


//////////////////////////////////////////////////////////////////////////
//
// The remap page a call from processor uiFrom runs as on this one: the
// two pages kept for the other processors (KERNAL_FORWARD_PROCESS_ID), in
// their order.
//
//////////////////////////////////////////////////////////////////////////
static uint8 KernalForwardPage(uint8 uiFrom)
{
	return (uint8)(KERNAL_FORWARD_PROCESS_ID + ((uiFrom < KernalProcessorNumber()) ? uiFrom + 1 : uiFrom));
}


//////////////////////////////////////////////////////////////////////////
//
// A call forwarded from another processor, or its answer, a process's end
// or the answer to KernalAskDeviceBanks, from a message: the call and the end wait for the forwarding
// context (KernalForwardMain), the answer wakes the process that
// forwarded it (KernalForwardCall).
//
//////////////////////////////////////////////////////////////////////////
static void KernalCallMessage(uint8 uiFrom, SKernalMessage* psMessage)
{
	if (psMessage->uiType == KERNAL_MESSAGE_CALL)
	{
		gauiKernalCallTags[uiFrom] = psMessage->uiTag;
		guiKernalCallsPending = (uint8)(guiKernalCallsPending | (1 << uiFrom));
		if (gauiKernalEndsPending[0] | gauiKernalEndsPending[1] | gauiKernalEndsPending[2])
		{
			guiKernalEndsFirst = (uint8)(guiKernalEndsFirst | (1 << uiFrom));
		}
	}
	else if (psMessage->uiType == KERNAL_MESSAGE_LOAD)
	{
		gauiKernalLoads[uiFrom] = psMessage->auiData[0];
		guiKernalLoadsIn = (uint8)(guiKernalLoadsIn | (1 << uiFrom));
	}
	else if (psMessage->uiType == KERNAL_MESSAGE_PROCESS_ENDED)
	{
		if ((psMessage->auiData[0] < KERNAL_MAX_PROCESSORS) && (psMessage->auiData[1] >= KERNAL_PROCESS_BASE_ID))
		{
			gauiKernalEndsPending[psMessage->auiData[0]] |= (uint16)(1 << (psMessage->auiData[1] - KERNAL_PROCESS_BASE_ID));
		}
	}
	else if (psMessage->uiType == KERNAL_MESSAGE_BANKS_DONE)
	{
		if (psMessage->uiTag == guiKernalBanksTag)
		{
			guiKernalBanksResult = (uint16)KernalGetLong(psMessage->auiData);
			guiKernalBanksAddress = KernalGetLong(&psMessage->auiData[4]);
			gbKernalBanksAnswered = true;
		}
	}
	else if (psMessage->uiTag == guiKernalAwaitedTag)
	{
		guiKernalCallRan = psMessage->auiData[0];
		gbKernalCallAnswered = true;
	}
	KernalEvent();
}


//////////////////////////////////////////////////////////////////////////
//
// The forwarding context's main (Q25, KernalStartForwarding): runs the
// calls the other processors forward, one at a time, sleeping between,
// and handles the ends of their processes.  A call that came after ends
// waits until they are handled (C12): its caller may be a new process
// with an ended one's ID, whose end would otherwise take its images and
// the console.  Doesn't return.
//
//////////////////////////////////////////////////////////////////////////
void KernalForwardMain(void)
{
	uint8	uiFrom;
	uint8	i;
	bool	bMore;

	for (;;)
	{
		bMore = false;
		for (uiFrom = 0; uiFrom < KERNAL_MAX_PROCESSORS; uiFrom++)
		{
			if ((guiKernalCallsPending & ~guiKernalEndsFirst) & (1 << uiFrom))
			{
				guiKernalCallsPending = (uint8)(guiKernalCallsPending & ~(1 << uiFrom));
				KernalServeCall(uiFrom, gauiKernalCallTags[uiFrom]);
				bMore = true;
			}
		}
		guiKernalEndsFirst = 0;
		for (uiFrom = 0; uiFrom < KERNAL_MAX_PROCESSORS; uiFrom++)
		{
			//Nearly always none has: looking at each bit regardless kept a satellite's UART waiting for 0.26ms.
			for (i = 0; (i < 16) && (gauiKernalEndsPending[uiFrom] != 0); i++)
			{
				if (gauiKernalEndsPending[uiFrom] & (1 << i))
				{
					gauiKernalEndsPending[uiFrom] &= (uint16)~(1 << i);
					KernalRemoteProcessEnded(uiFrom, (uint8)(KERNAL_PROCESS_BASE_ID + i));
					bMore = true;
				}
			}
		}
		if (!bMore)
		{
			KernalSleepForEvent();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Process uiProcess of processor uiProcessor ended: its files and
// handles here are closed, and MPU0 passes the end on to the other
// satellite (C6).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalRemoteProcessEnded(uint8 uiProcessor, uint8 uiProcess)
{
	uint16	uiCaller;

	uiCaller = (uint16)(((uint16)uiProcessor << KERNAL_DEVICE_PROCESSOR_SHIFT) | uiProcess);
	KernalFreeCallerResources(uiCaller);

	//Only MPU0 passes it on: a satellite that did sent it back to MPU0, which handled it again once the processor
	//had given the ID to a new process, closing its files and handles (C12).
	if (KernalProcessorNumber() == 0)
	{
		gcKernalScreen.ProcessEnded(KernalCallerOwner(uiCaller));
		KernalForegroundEnded(uiCaller);
		KernalPassEnd(uiProcessor, uiProcess);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Tells the processors processor uiProcessor's process uiProcess has
// ended (KERNAL_MESSAGE_PROCESS_ENDED), all but this one and uiProcessor:
// MPU0 tells the satellites, a satellite only MPU0.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalPassEnd(uint8 uiProcessor, uint8 uiProcess)
{
	SKernalMessage	sMessage;
	uint8			uiMe;
	uint8			uiTo;

	uiMe = KernalProcessorNumber();
	memset(&sMessage, 0, sizeof(SKernalMessage));
	sMessage.uiType = KERNAL_MESSAGE_PROCESS_ENDED;
	sMessage.auiData[0] = uiProcessor;
	sMessage.auiData[1] = uiProcess;
	for (uiTo = 0; uiTo < KERNAL_MAX_PROCESSORS; uiTo++)
	{
		if ((uiTo != uiMe) && (uiTo != uiProcessor) && ((uiMe == 0) || (uiTo == 0)))
		{
			KernalSendMessage(uiTo, &sMessage);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0 (C11): shared block uiShared's banks, uiBanks of them, put in the
// shared area for the satellites, or taken out if uiBanks is 0 (before
// MPU0's tables free them).
//
//////////////////////////////////////////////////////////////////////////
void KernalPublishShared(uint8 uiShared, uint8 uiBanks)
{
	uint16	uiPhysical;

	if (gpsKernalShared == NULL)
	{
		return;
	}
	gpsKernalShared->auiSharedSizes[uiShared - 1] = uiBanks;
	for (uiPhysical = 1; uiPhysical < KERNAL_NUM_BANKS; uiPhysical++)
	{
		if (gauiKernalBankOwners[uiPhysical] == uiShared)
		{
			gpsKernalShared->auiSharedOwners[uiPhysical] = (uiBanks != 0) ? uiShared : 0;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite (C11): shared block uiShared's banks, as MPU0 published
// them, marked as the block's in its own tables (uiOwner uiShared) or
// unmarked (0).  They aren't its pool's, so nothing else changes.
//
//////////////////////////////////////////////////////////////////////////
static void KernalMarkShared(uint8 uiShared, uint8 uiOwner)
{
	uint16	uiPhysical;

	for (uiPhysical = 1; uiPhysical < KERNAL_NUM_BANKS; uiPhysical++)
	{
		if (gpsKernalShared->auiSharedOwners[uiPhysical] == uiShared)
		{
			KernalSetBankOwner(uiPhysical, uiOwner);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite (C11): has MPU0 make a shared block of uiData banks
// (KERNAL_MESSAGE_SHARE), or count this processor as mapping block uiData
// (KERNAL_MESSAGE_MAP_SHARED); its first process to map one asks.  MPU0's
// KERNAL_PROCESS_* result; the block in *puiShared, its banks marked as
// its own (KernalMarkShared).
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalAskShared(uint8 uiType, uint8 uiData, uint8* puiShared)
{
	SKernalMessage	sMessage;
	uint16			uiResult;
	uint8			uiShared;

	if ((gpsKernalShared == NULL) || !KernalSatelliteAsk(uiType, uiData, KERNAL_MESSAGE_SHARED, &sMessage))
	{
		return KERNAL_PROCESS_NO_MEMORY;
	}
	uiResult = (uint16)(sMessage.auiData[0] | (sMessage.auiData[1] << 8));
	uiShared = sMessage.auiData[4];
	if ((uiResult == KERNAL_PROCESS_NONE) && (uiShared != 0) && (uiShared <= KERNAL_MAX_SHARED_BLOCKS))
	{
		gauiKernalSharedBanks[uiShared - 1] = gpsKernalShared->auiSharedSizes[uiShared - 1];
		KernalMarkShared(uiShared, uiShared);
		*puiShared = uiShared;
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite (C11): its last process mapping shared block uiShared has
// unmapped it: its banks are unmarked and MPU0 is told, which frees the
// block if no other processor maps it.
//
//////////////////////////////////////////////////////////////////////////
void KernalLeaveShared(uint8 uiShared)
{
	SKernalMessage	sMessage;

	KernalMarkShared(uiShared, 0);
	memset(&sMessage, 0, sizeof(SKernalMessage));
	sMessage.uiType = KERNAL_MESSAGE_UNMAP_SHARED;
	sMessage.auiData[0] = uiShared;
	KernalSendMessage(0, &sMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0's process (C10, Q27): the least busy processor that is up
// (KernalLoad), MPU0 if they are as busy, then MPU1.  Each satellite is
// asked, and the process sleeps until they have all answered, or a second
// has gone; one that doesn't answer is left out.  This processor if
// there are no satellites.
//
//////////////////////////////////////////////////////////////////////////
uint8 KernalPlaceProgram(void)
{
	SKernalMessage	sMessage;
	uint16			uiStart;
	uint8			uiAsked;
	uint8			uiBest;
	uint8			uiLoad;
	uint8			i;

	if ((gpsKernalShared == NULL) || (KernalProcessorNumber() != 0) || !KernalCanSleepForCall())
	{
		return KernalProcessorNumber();
	}
	KernalTakeGates(KERNAL_GATE(KERNAL_GATE_FORWARD));
	guiKernalLoadsIn = 0;
	uiAsked = 0;
	memset(&sMessage, 0, sizeof(SKernalMessage));
	sMessage.uiType = KERNAL_MESSAGE_ASK_LOAD;
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		if (KernalSendMessage(i, &sMessage))
		{
			uiAsked = (uint8)(uiAsked | (1 << i));
		}
	}
	uiStart = (uint16)guiKernalTicks;
	while ((guiKernalLoadsIn != uiAsked) && ((uint16)((uint16)guiKernalTicks - uiStart) < KERNAL_CHECK_TICKS))
	{
		KernalSleepForEventOrTicks(KERNAL_CHECK_TICKS);
	}
	uiBest = 0;
	uiLoad = KernalLoad();
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		if ((guiKernalLoadsIn & (1 << i)) && (gauiKernalLoads[i] < uiLoad))
		{
			uiBest = i;
			uiLoad = gauiKernalLoads[i];
		}
	}
	KernalLeaveGates(KERNAL_GATE(KERNAL_GATE_FORWARD));
	return uiBest;
}


//////////////////////////////////////////////////////////////////////////
//
// The running process uiProcess has ended: the other processors close
// the handles it had on their boards (C6), MPU0 telling the satellites,
// a satellite MPU0, which passes it on.
//
//////////////////////////////////////////////////////////////////////////
void KernalTellProcessEnded(uint8 uiProcess)
{
	if (gpsKernalShared != NULL)
	{
		KernalPassEnd(KernalProcessorNumber(), uiProcess);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite (C12): its process uiParent, which has the foreground, has
// started uiChild to run in it, so MPU0 gives it to uiChild
// (KERNAL_MESSAGE_FOREGROUND), before uiChild's first console call.
//
//////////////////////////////////////////////////////////////////////////
void KernalTellForeground(uint8 uiParent, uint8 uiChild)
{
	SKernalMessage	sMessage;

	memset(&sMessage, 0, sizeof(SKernalMessage));
	sMessage.uiType = KERNAL_MESSAGE_FOREGROUND;
	sMessage.auiData[0] = uiParent;
	sMessage.auiData[1] = uiChild;
	KernalSendMessage(0, &sMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: whether uiProgram (by processor and ID) is a program MPU0
// started on a satellite that hasn't ended (C12).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE bool KernalIsRemoteRunning(uint16 uiProgram)
{
	uint8	i;

	for (i = 0; i < KERNAL_MAX_REMOTE_PROGRAMS; i++)
	{
		if ((gasKernalRemotes[i].uiState == KERNAL_REMOTE_RUNNING) && (gasKernalRemotes[i].uiProcessor == (uint8)(uiProgram >> KERNAL_PROGRAM_PROCESSOR_SHIFT)) &&
			(gasKernalRemotes[i].uiProcess == (uint8)uiProgram))
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs processor uiFrom's forwarded call (its SKernalForwardedCall), in
// the forwarding context, and answers it.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalServeCall(uint8 uiFrom, uint16 uiTag)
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
	guiKernalForwardFlags = psCall->uiFlags;
	bRan = KernalRunForwardedCall(KernalForwardPage(uiFrom), psCall->uiCall, psCall->auiPage, &sRegisters, psCall->uiCaller);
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
// The forwarding context: a board's uiBanks banks from uiPhysical mapped
// into uiOwner's memory (KernalCallerOwner's byte for another processor's
// process), or taken out of it at *puiAddress (uiType,
// KERNAL_MESSAGE_MAP_BANKS or _UNMAP_BANKS).  Its processor does it, as
// its threads can change its page while its call waits here, and this
// sleeps for the answer: when it returns the banks are in or out.  A
// KERNAL_PROCESS_* result.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE uint16 KernalAskDeviceBanks(uint8 uiType, uint8 uiOwner, uint8 uiPhysical, uint16 uiBanks, uint32* puiAddress)
{
	SKernalMessage	sMessage;
	uint32			uiStart;

	guiKernalBanksTag++;
	gbKernalBanksAnswered = false;
	memset(&sMessage, 0, sizeof(SKernalMessage));
	sMessage.uiType = uiType;
	sMessage.uiTag = guiKernalBanksTag;
	sMessage.auiData[0] = (uint8)(uiOwner | 0xF0);
	sMessage.auiData[1] = uiPhysical;
	sMessage.auiData[2] = (uint8)uiBanks;
	KernalPutLong(&sMessage.auiData[4], *puiAddress);
	if (!KernalSendMessage((uint8)((uiOwner >> 4) - 1), &sMessage))
	{
		return KERNAL_PROCESS_NO_PROCESSOR;
	}
	uiStart = guiKernalTicks;
	while (!gbKernalBanksAnswered)
	{
		if (guiKernalTicks - uiStart >= KERNAL_FORWARD_TICKS)
		{
			return KERNAL_PROCESS_NO_PROCESSOR;
		}
		KernalSleepForEventOrTicks(KERNAL_FORWARD_TICKS);
	}
	*puiAddress = guiKernalBanksAddress;
	return guiKernalBanksResult;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: a message a satellite sent it outside a check: a call (C4), a
// request for banks for its pool (C9), or for the maths tables (C13).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalServeMessage(uint8 uiFrom, SKernalMessage* psMessage)
{
	SKernalMessage	sAnswer;

	if ((psMessage->uiType == KERNAL_MESSAGE_CALL) || (psMessage->uiType == KERNAL_MESSAGE_CALL_DONE) || (psMessage->uiType == KERNAL_MESSAGE_PROCESS_ENDED) ||
		(psMessage->uiType == KERNAL_MESSAGE_LOAD) || (psMessage->uiType == KERNAL_MESSAGE_BANKS_DONE))
	{
		KernalCallMessage(uiFrom, psMessage);
	}
	else if (psMessage->uiType == KERNAL_MESSAGE_ASK_BANKS)
	{
		memset(&sAnswer, 0, sizeof(SKernalMessage));
		sAnswer.uiType = KERNAL_MESSAGE_GIVE_BANKS;
		sAnswer.uiTag = psMessage->uiTag;
		sAnswer.auiData[0] = KernalGiveSatelliteBanks(uiFrom, (psMessage->auiData[0] < KERNAL_MESSAGE_DATA) ? psMessage->auiData[0] : (uint8)(KERNAL_MESSAGE_DATA - 1), &sAnswer.auiData[1]);
		KernalSendMessage(uiFrom, &sAnswer);
	}
	else if (psMessage->uiType == KERNAL_MESSAGE_LOAD_TABLES)
	{
		memset(&sAnswer, 0, sizeof(SKernalMessage));
		sAnswer.uiType = KERNAL_MESSAGE_TABLES_LOADED;
		sAnswer.uiTag = psMessage->uiTag;
		KernalPutLong(sAnswer.auiData, KernalLoadMathTables());
		KernalSendMessage(uiFrom, &sAnswer);
	}
	else if ((psMessage->uiType == KERNAL_MESSAGE_PROGRAM_STARTED) || (psMessage->uiType == KERNAL_MESSAGE_PROGRAM_ENDED))
	{
		KernalRemoteAnswered(uiFrom, psMessage);
	}
	else if ((psMessage->uiType == KERNAL_MESSAGE_SHARE) || (psMessage->uiType == KERNAL_MESSAGE_MAP_SHARED))
	{
		memset(&sAnswer, 0, sizeof(SKernalMessage));
		sAnswer.uiType = KERNAL_MESSAGE_SHARED;
		sAnswer.uiTag = psMessage->uiTag;
		KernalPutLong(sAnswer.auiData, KernalSatelliteShared(psMessage->uiType == KERNAL_MESSAGE_SHARE, psMessage->auiData[0], &sAnswer.auiData[4]));
		KernalSendMessage(uiFrom, &sAnswer);
	}
	else if (psMessage->uiType == KERNAL_MESSAGE_UNMAP_SHARED)
	{
		KernalDropShared(psMessage->auiData[0]);
	}
	else if (psMessage->uiType == KERNAL_MESSAGE_FOREGROUND)
	{
		KernalPassForeground((uint16)(((uint16)uiFrom << KERNAL_DEVICE_PROCESSOR_SHIFT) | psMessage->auiData[0]), (uint16)(((uint16)uiFrom << KERNAL_DEVICE_PROCESSOR_SHIFT) | psMessage->auiData[1]));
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
// A satellite: sends MPU0 a message of uiType with uiData first in its
// data, and waits up to KERNAL_FORWARD_TICKS for its answer of uiAnswer
// (the same tag), in psMessage, answering other messages meanwhile.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static bool KernalSatelliteAsk(uint8 uiType, uint8 uiData, uint8 uiAnswer, SKernalMessage* psMessage)
{
	uint16	uiStart;
	uint16	uiTag;
	uint8	uiFrom;

	guiKernalForwardTag++;
	uiTag = guiKernalForwardTag;
	memset(psMessage, 0, sizeof(SKernalMessage));
	psMessage->uiType = uiType;
	psMessage->uiTag = uiTag;
	psMessage->auiData[0] = uiData;
	if (!KernalSendMessage(0, psMessage))
	{
		return false;
	}

	uiStart = (uint16)guiKernalTicks;
	while ((uint16)((uint16)guiKernalTicks - uiStart) < KERNAL_FORWARD_TICKS)
	{
		gbKernalSignalled = 0;
		for (uiFrom = 0; uiFrom < KERNAL_MAX_PROCESSORS; uiFrom++)
		{
			while (KernalReceiveMessage(uiFrom, psMessage))
			{
				if ((uiFrom == 0) && (psMessage->uiType == uiAnswer) && (psMessage->uiTag == uiTag))
				{
					return true;
				}
				KernalSatelliteMessage(psMessage);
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
// A process, or the forwarding context: sends processor uiTo its call
// (KERNAL_MESSAGE_CALL) and sleeps until the answer comes
// (KernalCallMessage), up to uiTicks, other processes running meanwhile.
// Whether it ran.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalSleepForCall(uint8 uiTo, uint32 uiTicks)
{
	SKernalMessage	sMessage;
	uint32			uiStart;

	guiKernalForwardTag++;
	guiKernalAwaitedTag = guiKernalForwardTag;
	gbKernalCallAnswered = false;
	memset(&sMessage, 0, sizeof(SKernalMessage));
	sMessage.uiType = KERNAL_MESSAGE_CALL;
	sMessage.uiTag = guiKernalForwardTag;
	if (!KernalSendMessage(uiTo, &sMessage))
	{
		return false;
	}
	uiStart = guiKernalTicks;
	while (!gbKernalCallAnswered && (guiKernalTicks - uiStart < uiTicks))
	{
		KernalSleepForEventOrTicks(uiTicks - (guiKernalTicks - uiStart));
	}
	return gbKernalCallAnswered && (guiKernalCallRan != 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Call uiCall as the process whose remap page is puiPage would, with A,
// X and Y, run by processor uiTo (C4, C5).  A process's call, or the
// forwarding context's passing one on, sleeps for the answer
// (KernalSleepForCall), one at a time (the forward gate), up to uiTicks;
// a satellite's kernal's goes to MPU0 and waits up to
// KERNAL_FORWARD_TICKS, answering other messages meanwhile.  The
// registers the call left come back in puiA, puiX and puiY.  False if it
// wasn't run.  A call to the other satellite goes through MPU0, whose
// forwarding context passes it on: a satellite can't signal another.
//
//////////////////////////////////////////////////////////////////////////
bool KernalForwardCall(uint8 uiTo, uint8 uiCall, const uint8* puiPage, uint16* puiA, uint16* puiX, uint16* puiY, uint32 uiTicks)
{
	SKernalForwardedCall*	psCall;
	SKernalMessage			sMessage;
	uint8					uiProcessor;
	bool					bSleep;
	bool					bRan;

	uiProcessor = KernalProcessorNumber();
	bSleep = KernalCanSleepForCall();
	if ((gpsKernalShared == NULL) || (uiTo == uiProcessor) || (uiTo >= KERNAL_MAX_PROCESSORS) || (!bSleep && ((uiProcessor == 0) || (uiTo != 0))))
	{
		return false;
	}
	if ((uiProcessor != 0) && (uiTo != 0))
	{
		uiTo = 0;
	}
	if (bSleep)
	{
		KernalTakeGates(KERNAL_GATE(KERNAL_GATE_FORWARD));
	}
	psCall = &gpsKernalShared->asCalls[uiProcessor];
	memcpy(psCall->auiPage, puiPage, sizeof(psCall->auiPage));
	psCall->uiA = *puiA;
	psCall->uiX = *puiX;
	psCall->uiY = *puiY;
	psCall->uiCall = uiCall;
	psCall->uiCaller = KernalCallerID();
	psCall->uiFlags = KernalCallerFlags();

	if (bSleep)
	{
		bRan = KernalSleepForCall(uiTo, uiTicks);
	}
	else
	{
		bRan = KernalSatelliteAsk(KERNAL_MESSAGE_CALL, 0, KERNAL_MESSAGE_CALL_DONE, &sMessage) && (sMessage.auiData[0] != 0);
	}
	*puiA = psCall->uiA;
	*puiX = psCall->uiX;
	*puiY = psCall->uiY;
	if (bSleep)
	{
		KernalLeaveGates(KERNAL_GATE(KERNAL_GATE_FORWARD));
	}
	return bRan;
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite (C9): asks MPU0 for uiCount banks for its pool (at least
// KERNAL_POOL_BANKS, at most what a message holds), and adds the ones it
// gives to its tables, free.  False if it gave none.
//
//////////////////////////////////////////////////////////////////////////
bool KernalAskForBanks(uint16 uiCount)
{
	SKernalMessage	sMessage;
	uint8			uiBank;
	uint8			i;

	if (uiCount < KERNAL_POOL_BANKS)
	{
		uiCount = KERNAL_POOL_BANKS;
	}
	if (uiCount > KERNAL_MESSAGE_DATA - 1)
	{
		uiCount = KERNAL_MESSAGE_DATA - 1;
	}
	if ((gpsKernalShared == NULL) || !KernalSatelliteAsk(KERNAL_MESSAGE_ASK_BANKS, (uint8)uiCount, KERNAL_MESSAGE_GIVE_BANKS, &sMessage))
	{
		return false;
	}
	for (i = 0; (i < sMessage.auiData[0]) && (i < KERNAL_MESSAGE_DATA - 1); i++)
	{
		uiBank = sMessage.auiData[1 + i];
		if ((uiBank >= KERNAL_MAIN_MEMORY_BANK) && (gauiKernalBanks[uiBank] == KERNAL_BANK_ABSENT))
		{
			KernalSetBankUse(uiBank, KERNAL_BANK_PROCESS);
		}
	}
	gsKernalStatus.uiMainBanks = KernalNumMainBanks();
	return sMessage.auiData[0] != 0;
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite (C13): has MPU0 load the maths tables, into the banks it
// maps too.  A KERNAL_RESULT_*.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalAskForTables(void)
{
	SKernalMessage	sMessage;

	if ((gpsKernalShared == NULL) || !KernalSatelliteAsk(KERNAL_MESSAGE_LOAD_TABLES, 0, KERNAL_MESSAGE_TABLES_LOADED, &sMessage))
	{
		return KERNAL_RESULT_BAD_FILE;
	}
	return (uint16)(sMessage.auiData[0] | (sMessage.auiData[1] << 8));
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
	return KernalForwardCall(0, uiCall, auiPage, puiA, puiX, &uiY, KERNAL_FORWARD_TICKS);
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite, for MPU0's check: OS.SYS's size and first bytes through
// forwarded calls, in main memory from its own heap, copied to MPU0's at
// puiMain.  Then (C9) KERNAL_CHECK_LARGE bytes from its heap, more than
// the pool its first allocation brought, so it asks MPU0 again.  Answers
// with KERNAL_MESSAGE_CHECK_CALLED.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalCheckCall(uint8* puiMain, uint16 uiTag)
{
	SKernalMessage	sAnswer;
	uint8*			puiBuffer;
	void*			pvLarge;
	uint16			uiA;
	uint16			uiX;
	bool			bRan;

	puiBuffer = (uint8*)KernalMainMalloc(KERNAL_CHECK_CALL_SIZE, KERNAL_MAIN_ONE_BANK);
	if (puiBuffer == NULL)
	{
		return;
	}
	strcpy((char*)&puiBuffer[KERNAL_CHECK_PATH], KERNAL_OS_FILE);
	KernalPutLong(puiBuffer, (uint32)&puiBuffer[KERNAL_CHECK_PATH]);
	bRan = KernalForwardKernalCall(KERNAL_CALL_FILE_SIZE, puiBuffer, &uiA, &uiX);

	memset(&sAnswer, 0, sizeof(SKernalMessage));
	sAnswer.uiType = KERNAL_MESSAGE_CHECK_CALLED;
	sAnswer.uiTag = uiTag;
	KernalPutLong(&sAnswer.auiData[1], ((uint32)uiX << 16) | uiA);

	KernalPutLong(&puiBuffer[4], 0);
	KernalPutLong(&puiBuffer[8], (uint32)&puiBuffer[KERNAL_CHECK_BYTES]);
	KernalPutLong(&puiBuffer[12], KERNAL_CHECK_COUNT);
	bRan = bRan && KernalForwardKernalCall(KERNAL_CALL_FILE_READ, puiBuffer, &uiA, &uiX) && (uiA == KERNAL_PROCESS_NONE);
	sAnswer.auiData[0] = bRan ? 1 : 0;
	memcpy(puiMain, puiBuffer, KERNAL_CHECK_CALL_SIZE);

	pvLarge = KernalMainMalloc(KERNAL_CHECK_LARGE, KERNAL_MAIN_ANY_BANKS);
	sAnswer.auiData[5] = (pvLarge && (KernalNumMainBanks() > KERNAL_POOL_BANKS)) ? 1 : 0;
	KernalMainFree(pvLarge);
	KernalMainFree(puiBuffer);
	KernalSendMessage(0, &sAnswer);
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite: describes its sockets in the shared area (C5).
//
//////////////////////////////////////////////////////////////////////////
static void KernalReportBoards(void)
{
	SKernalSharedBoard*	psBoard;
	SKernalDevice*		psDevice;
	CKernalDriver*		pcDriver;
	uint16				i;

	for (i = 0; i < KERNAL_SATELLITE_NUM_SLOTS; i++)
	{
		psBoard = &gpsKernalShared->aasBoards[KernalProcessorNumber()][i];
		psDevice = &gasKernalDevices[KERNAL_SATELLITE_FIRST_SLOT + i];
		memset(psBoard, 0, sizeof(SKernalSharedBoard));
		psBoard->uiState = (uint8)psDevice->uiState;
		if (psDevice->psROM)
		{
			psBoard->uiRevision = psDevice->psROM->uiRevision;
			//noinspection UnboundedFormat: a device ROM's text ends in its field, which is as long as this one.
			strcpy(psBoard->szName, psDevice->psROM->szName);
			//noinspection UnboundedFormat: as szName.
			strcpy(psBoard->szManufacturer, psDevice->psROM->szManufacturer);
			//noinspection UnboundedFormat: as szName.
			strcpy(psBoard->szDriverFile, psDevice->psROM->szDriverFile);
			pcDriver = KernalGetDriver(KERNAL_SATELLITE_FIRST_SLOT + i);
			psBoard->uiNumUnits = pcDriver ? (uint8)pcDriver->NumUnits() : 0;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite, for MPU0's check (C13): loads the maths tables through
// MPU0, and answers with the result and the banks it maps them from.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalSatelliteCheckTables(SKernalMessage* psMessage)
{
	SKernalMessage	sAnswer;

	memset(&sAnswer, 0, sizeof(SKernalMessage));
	sAnswer.uiType = KERNAL_MESSAGE_TABLES_CHECKED;
	sAnswer.uiTag = psMessage->uiTag;
	sAnswer.auiData[0] = (uint8)KernalAskForTables();
	memcpy(&sAnswer.auiData[1], gauiKernalTableBanks, KERNAL_NUM_TABLE_BANKS);
	KernalSendMessage(0, &sAnswer);
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite, for MPU0: loads the driver of the board in the socket the
// message names from the file MPU0 read into main memory, and answers
// with the result.  Late code: the satellite calls it through the shared
// area's pfLoadDriver.  The driver loader it calls is seldom code.
//
//////////////////////////////////////////////////////////////////////////
static void KernalSatelliteLoadDriver(SKernalMessage* psMessage)
{
	SKernalSharedBoard*	psBoard;
	SKernalMessage		sAnswer;
	CKernalDriver*		pcDriver;
	uint16				uiSlot;
	uint16				uiResult;

	uiResult = KERNAL_LOAD_NO_DRIVER;
	pcDriver = NULL;
	psBoard = NULL;
	uiSlot = 0;
	if (psMessage->auiData[0] < KERNAL_SATELLITE_NUM_SLOTS)
	{
		uiSlot = KERNAL_SATELLITE_FIRST_SLOT + psMessage->auiData[0];
		psBoard = &gpsKernalShared->aasBoards[KernalProcessorNumber()][psMessage->auiData[0]];
		if (gasKernalDevices[uiSlot].psROM && !KernalGetDriver(uiSlot))
		{
			uiResult = KernalLoadDriverFrom(uiSlot, (const uint8*)psBoard->uiFile, psBoard->uiFileSize);
			pcDriver = KernalGetDriver(uiSlot);
		}
	}
	if ((uiResult == KERNAL_LOAD_SUCCESS) && pcDriver)
	{
		gsKernalStatus.uiLoadedDrivers |= (uint32)1 << uiSlot;
		psBoard->uiLoaded = 1;
		psBoard->uiNumUnits = (uint8)pcDriver->NumUnits();
		KernalSetCopies();
	}
	memset(&sAnswer, 0, sizeof(SKernalMessage));
	sAnswer.uiType = KERNAL_MESSAGE_DRIVER_LOADED;
	sAnswer.uiTag = psMessage->uiTag;
	sAnswer.auiData[0] = (uint8)uiResult;
	sAnswer.auiData[1] = (uint8)(uiResult >> 8);
	KernalSendMessage(0, &sAnswer);
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite's answer to a message from another kernal.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalSatelliteMessage(SKernalMessage* psMessage)
{
	SKernalMessage	sAnswer;
	uint32			uiAddress;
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
	case KERNAL_MESSAGE_ASK_LOAD:
		sAnswer.uiType = KERNAL_MESSAGE_LOAD;
		sAnswer.auiData[0] = KernalLoad();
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
	case KERNAL_MESSAGE_CALL:
	case KERNAL_MESSAGE_CALL_DONE:
	case KERNAL_MESSAGE_PROCESS_ENDED:
		KernalCallMessage(uiFrom, psMessage);
		break;
	case KERNAL_MESSAGE_MAP_BANKS:
		sAnswer.uiType = KERNAL_MESSAGE_BANKS_DONE;
		uiAddress = 0;
		KernalPutLong(sAnswer.auiData, KernalMapDeviceBanks(psMessage->auiData[0], psMessage->auiData[1], psMessage->auiData[2], &uiAddress));
		KernalPutLong(&sAnswer.auiData[4], uiAddress);
		KernalSendMessage(uiFrom, &sAnswer);
		break;
	case KERNAL_MESSAGE_UNMAP_BANKS:
		sAnswer.uiType = KERNAL_MESSAGE_BANKS_DONE;
		KernalUnmapDeviceBanks(psMessage->auiData[0], KernalGetLong(&psMessage->auiData[4]), psMessage->auiData[1], psMessage->auiData[2]);
		KernalSendMessage(uiFrom, &sAnswer);
		break;
	case KERNAL_MESSAGE_CHECK_CALL:
		KernalCheckCall((uint8*)KernalGetLong(psMessage->auiData), psMessage->uiTag);
		break;
	case KERNAL_MESSAGE_CHECK_TABLES:
		KernalSatelliteCheckTables(psMessage);
		break;
	case KERNAL_MESSAGE_LOAD_DRIVER:
		if (gpsKernalShared->pfLoadDriver)
		{
			gpsKernalShared->pfLoadDriver(psMessage);
		}
		break;
	case KERNAL_MESSAGE_RUN_PROGRAM:
		//Started by the kernal context (KernalSatelliteRun), never from within another wait.
		if (gbKernalRunPending)
		{
			sAnswer.uiType = KERNAL_MESSAGE_PROGRAM_STARTED;
			sAnswer.auiData[0] = KERNAL_PROCESS_NO_PROCESS;
			KernalSendMessage(uiFrom, &sAnswer);
		}
		else
		{
			memcpy(&gsKernalPendingRun, psMessage, sizeof(SKernalMessage));
			gbKernalRunPending = true;
		}
		break;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite's kernal once it is up: answers the messages it is sent,
// looking at its queues whenever it wakes (a signal, or a tick, so a lost
// signal costs a tick), and writes main memory without waiting while it
// is busy.  Once MPU0 has checked it, it is the scheduler's kernal
// context: it starts the programs MPU0 sends, tells MPU0 of those that
// have ended, and sleeps (KernalSleepForInterrupt) while its processes
// run.  Doesn't return.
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
				KernalTakeInterrupts();
			}
		}
		if (gbKernalRunPending && gpsKernalShared->uiLateReady)
		{
			memcpy(&sMessage, &gsKernalPendingRun, sizeof(SKernalMessage));
			gbKernalRunPending = false;
			gpsKernalShared->pfPrograms(&sMessage);
		}
		else if (gpsKernalShared && gpsKernalShared->uiLateReady)
		{
			gpsKernalShared->pfPrograms(NULL);
		}
		if (gbKernalBusy && gpsKernalShared)
		{
			gpsKernalShared->auiBusy[uiProcessor]++;
		}
		else if (!gbKernalSignalled && !gbKernalRunPending)
		{
			KernalSleepForInterrupt();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: whether its queue from uiFrom has a message of uiType with uiTag
// (others are served, or dropped), waiting up to KERNAL_CHECK_TICKS.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static bool KernalAwaitMessage(uint8 uiFrom, uint8 uiType, uint16 uiTag, SKernalMessage* psMessage)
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
			KernalSleepForInterrupt();
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: sends satellite uiTo a message of uiType, tagged for the check,
// with uiData's bytes first in its data.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static bool KernalTell(uint8 uiTo, uint8 uiType, uint32 uiData, SKernalMessage* psMessage)
{
	memset(psMessage, 0, sizeof(SKernalMessage));
	psMessage->uiType = uiType;
	psMessage->uiTag = KERNAL_CHECK_TAG + uiTo;
	KernalPutLong(psMessage->auiData, uiData);
	return KernalSendMessage(uiTo, psMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// KernalTell, then its answer of uiAnswer, in psMessage.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalAsk(uint8 uiTo, uint8 uiType, uint32 uiData, uint8 uiAnswer, SKernalMessage* psMessage)
{
	return KernalTell(uiTo, uiType, uiData, psMessage) && KernalAwaitMessage(uiTo, uiAnswer, KERNAL_CHECK_TAG + uiTo, psMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: lets uiTicks ticks pass.
//
//////////////////////////////////////////////////////////////////////////
static void KernalWaitTicks(uint16 uiTicks)
{
	uint16	uiStart;

	uiStart = (uint16)guiKernalTicks;
	while ((uint16)((uint16)guiKernalTicks - uiStart) < uiTicks)
	{
		KernalWaitForInterrupt();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, once the satellites are up: checks the messages (C3) and the
// forwarded calls (C4), and says what it found in the status's
// uiMessages.  Each satellite is pinged, and reads OS.SYS's size and first
// bytes through MPU0 (KernalCheckCall), which must match what MPU0 finds
// (its size on the card, its first bytes as they were loaded at
// KERNAL_OS_ADDRESS); MPU1 pings MPU2 through MPU0; then the satellites
// write main memory without stopping while MPU0 reads from the card: its
// DMA is in MPU0's slot only, so they needn't stop (Q23).
// KERNAL_MESSAGES_WROTE is set for one that was writing throughout, and
// KERNAL_MESSAGES_HEAP for one whose heap ran its calls and asked for more
// banks when it needed them (C9).  A seldom entry (Kernal.h).
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE void KernalCheckMessages(void)
{
	SKernalMessage	sMessage;
	CFatFile		cFile;
	uint8*			puiBuffer;
	lsize			uiRead;
	uint32			uiSize;
	uint16			auiBusy[KERNAL_MAX_PROCESSORS];
	uint8			i;

	gsKernalStatus.uiMessages = 0;
	puiBuffer = (uint8*)KernalMainMalloc(KERNAL_CHECK_READ, true);
	if (puiBuffer == NULL)
	{
		return;
	}
	uiSize = 0;
	cFile.Init(&gcKernalVolume);
	if (cFile.Open(KERNAL_OS_FILE, FAT_FILE_ACCESS_READ) == FAT_SUCCESS)
	{
		uiSize = cFile.Size();
	}

	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		if (KernalAsk(i, KERNAL_MESSAGE_PING, 0, KERNAL_MESSAGE_PONG, &sMessage))
		{
			gsKernalStatus.uiMessages |= (uint16)(KERNAL_MESSAGES_PONG << i);
		}
		memset(puiBuffer, 0, KERNAL_CHECK_CALL_SIZE);
		if (KernalAsk(i, KERNAL_MESSAGE_CHECK_CALL, (uint32)puiBuffer, KERNAL_MESSAGE_CHECK_CALLED, &sMessage) &&
			sMessage.auiData[0] && (uiSize != 0) && (KernalGetLong(&sMessage.auiData[1]) == uiSize) &&
			(memcmp(&puiBuffer[KERNAL_CHECK_BYTES], (const void*)KERNAL_OS_ADDRESS, KERNAL_CHECK_COUNT) == 0))
		{
			gsKernalStatus.uiMessages |= (uint16)(KERNAL_MESSAGES_CALLED << i);
			if (sMessage.auiData[5])
			{
				gsKernalStatus.uiMessages |= (uint16)(KERNAL_MESSAGES_HEAP << i);
			}
		}
	}
	if ((gsKernalStatus.uiMessages & ((KERNAL_MESSAGES_PONG << 1) | (KERNAL_MESSAGES_PONG << 2))) == ((KERNAL_MESSAGES_PONG << 1) | (KERNAL_MESSAGES_PONG << 2)) &&
		KernalAsk(1, KERNAL_MESSAGE_PING_OTHER, 2, KERNAL_MESSAGE_OTHER_ANSWERED, &sMessage) && (sMessage.auiData[0] == 2))
	{
		gsKernalStatus.uiMessages |= KERNAL_MESSAGES_RELAYED;
	}

	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		KernalTell(i, KERNAL_MESSAGE_BUSY, 1, &sMessage);
	}
	KernalWaitTicks(2);
	memcpy(auiBusy, (const void*)gpsKernalShared->auiBusy, sizeof(auiBusy));
	cFile.Read(puiBuffer, KERNAL_CHECK_READ, &uiRead);
	cFile.Close();
	KernalWaitTicks(2);
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		if ((gsKernalStatus.uiMessages & (KERNAL_MESSAGES_PONG << i)) && (gpsKernalShared->auiBusy[i] != auiBusy[i]) && (auiBusy[i] != 0))
		{
			gsKernalStatus.uiMessages |= (uint16)(KERNAL_MESSAGES_WROTE << i);
		}
		KernalTell(i, KERNAL_MESSAGE_BUSY, 0, &sMessage);
	}
	KernalMainFree(puiBuffer);
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: KernalTell, then its answer of uiAnswer, in psMessage, waiting up
// to KERNAL_LONG_WAITS seconds: for a satellite that has a file to read.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static bool KernalAskLong(uint8 uiTo, uint8 uiType, uint32 uiData, uint8 uiAnswer, SKernalMessage* psMessage)
{
	uint8	i;

	if (!KernalTell(uiTo, uiType, uiData, psMessage))
	{
		return false;
	}
	for (i = 0; i < KERNAL_LONG_WAITS; i++)
	{
		if (KernalAwaitMessage(uiTo, uiAnswer, KERNAL_CHECK_TAG + uiTo, psMessage))
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, once the satellites' drivers are loaded: each satellite loads the
// maths tables through it (C13), and says which banks it maps them from,
// which must be MPU0's.  uiTables says which did.
//
//////////////////////////////////////////////////////////////////////////
static void KernalCheckTables(void)
{
	SKernalMessage	sMessage;
	uint8			i;

	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		if ((gsKernalStatus.uiProcessors & (1 << i)) && KernalAskLong(i, KERNAL_MESSAGE_CHECK_TABLES, 0, KERNAL_MESSAGE_TABLES_CHECKED, &sMessage) &&
			(sMessage.auiData[0] == KERNAL_RESULT_SUCCESS) && (memcmp(&sMessage.auiData[1], gauiKernalTableBanks, KERNAL_NUM_TABLE_BANKS) == 0) &&
			(KernalLoadMathTables() == KERNAL_RESULT_SUCCESS))
		{
			gsKernalStatus.uiTables |= (uint16)(1 << i);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: reads psBoard's driver file from the card into main memory and
// has satellite uiProcessor load it into socket 16 + uiIndex (C5).
// Returns the KERNAL_LOAD_* result.  A satellite that hasn't answered in
// KERNAL_LONG_WAITS seconds may still be reading the file, so it is kept.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalSendDriver(uint8 uiProcessor, uint8 uiIndex, SKernalSharedBoard* psBoard)
{
	char			szPath[sizeof(KERNAL_DRIVER_DIRECTORY) + DEVICE_ROM_DRIVER_LENGTH];
	SKernalMessage	sMessage;
	CFatFile		cFile;
	uint8*			puiFile;
	lsize			uiRead;
	uint16			uiResult;

	strcpy(szPath, KERNAL_DRIVER_DIRECTORY);
	strcat(szPath, psBoard->szDriverFile);
	if (KernalOpenOn(&cFile, &gcKernalVolume, szPath, FAT_FILE_ACCESS_READ) != FAT_SUCCESS)
	{
		return KERNAL_LOAD_NOT_FOUND;
	}
	psBoard->uiFileSize = cFile.Size();
	puiFile = (uint8*)KernalMainMalloc(psBoard->uiFileSize, true);
	uiResult = KERNAL_LOAD_NO_MEMORY;
	if (puiFile)
	{
		psBoard->uiFile = (uint32)puiFile;
		uiResult = KERNAL_LOAD_BAD_FILE;
		if ((cFile.Read(puiFile, psBoard->uiFileSize, &uiRead) == FAT_SUCCESS) && (uiRead == psBoard->uiFileSize))
		{
			uiResult = KERNAL_LOAD_NO_DRIVER;
			if (KernalAskLong(uiProcessor, KERNAL_MESSAGE_LOAD_DRIVER, uiIndex, KERNAL_MESSAGE_DRIVER_LOADED, &sMessage))
			{
				uiResult = (uint16)(sMessage.auiData[0] | (sMessage.auiData[1] << 8));
				KernalFindCopiers();
			}
			else
			{
				puiFile = NULL;
			}
		}
		if (puiFile)
		{
			KernalMainFree(puiFile);
		}
	}
	cFile.Close();
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, once the satellites are checked: each satellite board's driver
// file that it didn't start itself is sent to it (KernalSendDriver).
// uiSatelliteDrivers says which were loaded; uiDriverError is the last
// that failed's result.  A seldom entry (Kernal.h).
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE void KernalLoadSatelliteDrivers(void)
{
	SKernalSharedBoard*	psBoard;
	uint16				uiResult;
	uint8				uiProcessor;
	uint8				i;

	for (uiProcessor = 1; uiProcessor < KERNAL_MAX_PROCESSORS; uiProcessor++)
	{
		for (i = 0; (i < KERNAL_SATELLITE_NUM_SLOTS) && (gsKernalStatus.uiProcessors & (1 << uiProcessor)); i++)
		{
			psBoard = &gpsKernalShared->aasBoards[uiProcessor][i];
			if ((psBoard->uiState == KERNAL_DEVICE_PRESENT) && (psBoard->szDriverFile[0] != '\0') && (psBoard->uiNumUnits == 0))
			{
				uiResult = KernalSendDriver(uiProcessor, i, psBoard);
				if (uiResult == KERNAL_LOAD_SUCCESS)
				{
					gsKernalStatus.uiSatelliteDrivers |= (uint16)(1 << ((uiProcessor - 1) * KERNAL_SATELLITE_NUM_SLOTS + i));
				}
				else
				{
					gsKernalStatus.uiDriverError = uiResult;
				}
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0's list of boards after its own (KernalDeviceInfo): the
// uiIndex'th present board of the satellites that are up, in processor
// and socket order, and its socket in *puiSlot (with the processor above
// KERNAL_DEVICE_PROCESSOR_SHIFT).  NULL after the last.
//
//////////////////////////////////////////////////////////////////////////
SKernalSharedBoard* KernalSatelliteBoard(uint16 uiIndex, uint16* puiSlot)
{
	SKernalSharedBoard*	psBoard;
	uint8				uiProcessor;
	uint8				i;

	if (gpsKernalShared == NULL)
	{
		return NULL;
	}
	for (uiProcessor = 1; uiProcessor < KERNAL_MAX_PROCESSORS; uiProcessor++)
	{
		for (i = 0; (i < KERNAL_SATELLITE_NUM_SLOTS) && (gsKernalStatus.uiProcessors & (1 << uiProcessor)); i++)
		{
			psBoard = &gpsKernalShared->aasBoards[uiProcessor][i];
			if (psBoard->uiState != KERNAL_DEVICE_PRESENT)
			{
				continue;
			}
			if (uiIndex == 0)
			{
				*puiSlot = (uint16)(((uint16)uiProcessor << KERNAL_DEVICE_PROCESSOR_SHIFT) | (KERNAL_SATELLITE_FIRST_SLOT + i));
				return psBoard;
			}
			uiIndex--;
		}
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, with the card mounted and before the maths tables are loaded
// (KernalProcessors.h): on Mainboard Full, puts OS.SYS and OS2.SYS from
// the card in the boot block at the tables' first bank, releases MPU1 and
// MPU2, and waits up to KERNAL_SATELLITE_TIMEOUT for each to say it is up.
// One that doesn't is held in reset again (it may not be fitted).  The
// status's uiProcessors says which are up; KernalCheckSatellites checks
// them.  True if one is: its requests' handler is then set by the caller,
// as this is seldom code (HCP65Kernal.vcxproj's SeldomEntries), which an
// interrupt never reaches.
//
//////////////////////////////////////////////////////////////////////////
bool KernalStartSatellites(void)
{
	SKernalBootBlock*	psBlock;
	uint32				uiOffset;
	uint16				uiStart;
	uint8				uiHeld;
	uint8				i;

	gsKernalStatus.uiProcessors = 1;
	if (!KernalIsMainboardFull())
	{
		return false;
	}
	for (i = 1; i < KERNAL_NUM_TABLE_BANKS; i++)
	{
		if (gauiKernalTableBanks[i] != gauiKernalTableBanks[0] + i)
		{
			return false;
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
		return false;
	}
	gpsKernalShared = (SKernalShared*)KernalMainMalloc(sizeof(SKernalShared), true);
	if (gpsKernalShared == NULL)
	{
		return false;
	}
	memset(gpsKernalShared, 0, sizeof(SKernalShared));
	memcpy(gpsKernalShared->auiTableBanks, gauiKernalTableBanks, KERNAL_NUM_TABLE_BANKS);
	gpsKernalShared->uiSeldom = guiKernalSeldom;
	gpsKernalShared->uiForeground = KernalForegroundID();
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
	return gsKernalStatus.uiProcessors != 1;
}


//////////////////////////////////////////////////////////////////////////
//
// A satellite's kernal context (late code, which MPU0 points
// pfPrograms at): with psMessage, starts the program MPU0 sent
// (KERNAL_MESSAGE_RUN_PROGRAM), as a process of its own, and answers;
// with NULL, tells MPU0 of each such process that has ended and forgets
// it.  The scheduler and the forwarding context (Q25) start with the
// first.
//
//////////////////////////////////////////////////////////////////////////
static void KernalSatellitePrograms(SKernalMessage* psMessage)
{
	SKernalMessage	sAnswer;
	const uint8*	puiBytes;
	uint32			uiSize;
	uint16			uiResult;
	uint16			uiExitCode;
	uint8			uiProcess;

	memset(&sAnswer, 0, sizeof(SKernalMessage));
	if (!KernalIsSchedulerRunning())
	{
		KernalInitScheduler();
		KernalStartForwarding();
	}
	if (psMessage)
	{
		puiBytes = (const uint8*)KernalGetLong(psMessage->auiData);
		uiSize = KernalGetLong(&psMessage->auiData[4]);
		uiProcess = 0;
		uiResult = KernalCreateProcessFrom((const char*)&puiBytes[uiSize], puiBytes, uiSize, (const char*)&puiBytes[uiSize + KERNAL_PROGRAM_PATH_LENGTH],
										   (uint8)(KERNAL_PROCESS_BACKGROUND | (psMessage->auiData[10] & KERNAL_PROCESS_SHARE)), &uiProcess);
		if (uiResult == KERNAL_PROCESS_NONE)
		{
			gauiKernalRunTags[uiProcess - KERNAL_PROCESS_BASE_ID] = psMessage->uiTag;
		}
		sAnswer.uiType = KERNAL_MESSAGE_PROGRAM_STARTED;
		sAnswer.uiTag = psMessage->uiTag;
		sAnswer.auiData[0] = (uint8)uiResult;
		sAnswer.auiData[1] = (uint8)(uiResult >> 8);
		sAnswer.auiData[2] = uiProcess;
		KernalSendMessage(0, &sAnswer);
		return;
	}

	//The kernal context's own children are MPU0's programs (orphans are forgotten as they end).  A pending IRQ is let in
	//before the first and before each: this runs with I set at every signal, and with a copy job of the board's before it
	//was longer than a UART's FIFO waits.  No driver is in a call here.
	KernalTakeInterrupts();
	for (uiProcess = KernalNextProcess(0); uiProcess != 0; uiProcess = KernalNextProcess(uiProcess))
	{
		KernalTakeInterrupts();
		if (KernalProcessParent(uiProcess) != KERNAL_KERNAL_CONTEXT)
		{
			continue;
		}
		uiExitCode = 0;
		uiResult = KernalWaitForProcess(uiProcess, 0, &uiExitCode);
		if ((uiResult != KERNAL_PROCESS_RUNNING) && (uiResult != KERNAL_PROCESS_NOT_CHILD))
		{
			sAnswer.uiType = KERNAL_MESSAGE_PROGRAM_ENDED;
			sAnswer.uiTag = gauiKernalRunTags[uiProcess - KERNAL_PROCESS_BASE_ID];
			sAnswer.auiData[0] = (uint8)uiResult;
			sAnswer.auiData[1] = (uint8)(uiResult >> 8);
			sAnswer.auiData[2] = (uint8)uiExitCode;
			sAnswer.auiData[3] = (uint8)(uiExitCode >> 8);
			KernalSendMessage(0, &sAnswer);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: a satellite's answer about a program MPU0 started on it
// (KERNAL_MESSAGE_PROGRAM_STARTED or _ENDED), into its entry in the table
// of remote programs, if the tag is still the entry's.
//
//////////////////////////////////////////////////////////////////////////
static void KernalRemoteAnswered(uint8 uiFrom, SKernalMessage* psMessage)
{
	SKernalRemoteProgram*	psRemote;
	uint8					uiIndex;

	uiIndex = (uint8)psMessage->uiTag;
	if (uiIndex >= KERNAL_MAX_REMOTE_PROGRAMS)
	{
		return;
	}
	psRemote = &gasKernalRemotes[uiIndex];
	if ((psRemote->uiState == KERNAL_REMOTE_FREE) || (psRemote->uiTag != psMessage->uiTag) || (psRemote->uiProcessor != uiFrom))
	{
		return;
	}
	if (psMessage->uiType == KERNAL_MESSAGE_PROGRAM_STARTED)
	{
		psRemote->uiStarted = (uint16)(psMessage->auiData[0] | (psMessage->auiData[1] << 8));
		psRemote->uiProcess = psMessage->auiData[2];
		psRemote->uiState = KERNAL_REMOTE_RUNNING;
	}
	else
	{
		psRemote->uiResult = (uint16)(psMessage->auiData[0] | (psMessage->auiData[1] << 8));
		psRemote->uiExitCode = (uint16)(psMessage->auiData[2] | (psMessage->auiData[3] << 8));
		psRemote->uiState = KERNAL_REMOTE_ENDED;
	}
	KernalEvent();
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, on the file stack, for KernalStartRemote: reads
// gszKernalRemotePath into main memory, its path after its bytes and its
// arguments after that (KERNAL_PROGRAM_PATH_LENGTH on; both short enough,
// as KernalStartRemote checks).
//
//////////////////////////////////////////////////////////////////////////
static void KernalReadRemoteJob(void)
{
	CFatFile	cFile;
	EFatCode	eResult;
	lsize		uiRead;
	uint32		uiDone;
	uint32		uiPiece;

	gpuiKernalRemoteBytes = NULL;
	eResult = KernalOpenPath(&cFile, gszKernalRemotePath, FAT_FILE_ACCESS_READ);
	if (eResult != FAT_SUCCESS)
	{
		guiKernalRemoteResult = KernalOpenResult(eResult, KERNAL_PROCESS_NOT_FOUND);
		return;
	}
	guiKernalRemoteSize = cFile.Size();
	guiKernalRemoteResult = KERNAL_PROCESS_NO_MEMORY;
	gpuiKernalRemoteBytes = (uint8*)KernalMainMalloc(guiKernalRemoteSize + KERNAL_PROGRAM_PATH_LENGTH + KERNAL_COMMAND_LINE_SIZE, KERNAL_MAIN_ANY_BANKS);
	if (gpuiKernalRemoteBytes)
	{
		//Read a piece at a time, none crossing a bank: the SD Card Board's DMA doesn't count past one.
		guiKernalRemoteResult = KERNAL_PROCESS_BAD_FILE;
		for (uiDone = 0; uiDone < guiKernalRemoteSize; uiDone += uiPiece)
		{
			uiPiece = 0x10000 - (((uint32)gpuiKernalRemoteBytes + uiDone) & 0xFFFF);
			if (uiPiece > guiKernalRemoteSize - uiDone)
			{
				uiPiece = guiKernalRemoteSize - uiDone;
			}
			if ((cFile.Read(&gpuiKernalRemoteBytes[uiDone], uiPiece, &uiRead) != FAT_SUCCESS) || (uiRead != uiPiece))
			{
				break;
			}
		}
		if (uiDone >= guiKernalRemoteSize)
		{
			//noinspection UnboundedFormat: the caller found it shorter than KERNAL_PROGRAM_PATH_LENGTH, which the block has room for.
			strcpy((char*)&gpuiKernalRemoteBytes[guiKernalRemoteSize], gszKernalRemotePath);
			//noinspection UnboundedFormat: as the path: the block has KERNAL_COMMAND_LINE_SIZE for it.
			strcpy((char*)&gpuiKernalRemoteBytes[guiKernalRemoteSize + KERNAL_PROGRAM_PATH_LENGTH], gszKernalRemoteArguments);
			guiKernalRemoteResult = KERNAL_PROCESS_NONE;
		}
		else
		{
			KernalMainFree(gpuiKernalRemoteBytes);
			gpuiKernalRemoteBytes = NULL;
		}
	}
	cFile.Close();
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0's start call for satellite uiProcessor (C1, C10), from the running
// process's call: reads szPath (shorter than KERNAL_PROGRAM_PATH_LENGTH) into main
// memory, has the satellite run it with szArguments, and sleeps until it
// answers.  The program is the caller's child: its ID, with the
// processor's number above KERNAL_PROGRAM_PROCESSOR_SHIFT, goes in
// *puiProgram.  KERNAL_PROCESS_NONE, or why it didn't start
// (KERNAL_PROCESS_NO_PROCESSOR if the satellite isn't up or doesn't
// answer in KERNAL_FORWARD_TICKS, when the bytes are kept: it may yet
// read them).
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalStartRemote(const char* szPath, const char* szArguments, uint8 uiFlags, uint8 uiProcessor, uint16* puiProgram)
{
	SKernalRemoteProgram*	psRemote;
	SKernalMessage			sMessage;
	uint8*					puiBytes;
	uint32					uiStart;
	uint16					uiResult;
	uint8					i;

	if ((gpsKernalShared == NULL) || (KernalProcessorNumber() != 0) || (uiProcessor >= KERNAL_MAX_PROCESSORS) || ((gsKernalStatus.uiProcessors & (1 << uiProcessor)) == 0))
	{
		return KERNAL_PROCESS_NO_PROCESSOR;
	}
	for (i = 0; i < KERNAL_MAX_REMOTE_PROGRAMS; i++)
	{
		if (gasKernalRemotes[i].uiState == KERNAL_REMOTE_FREE)
		{
			break;
		}
	}
	if (i == KERNAL_MAX_REMOTE_PROGRAMS)
	{
		return KERNAL_PROCESS_NO_PROCESS;
	}
	if (strlen(szPath) >= KERNAL_PROGRAM_PATH_LENGTH)
	{
		return KERNAL_PROCESS_NOT_FOUND;
	}
	if (strlen(szArguments) >= KERNAL_COMMAND_LINE_SIZE)
	{
		return KERNAL_PROCESS_BAD_ARGUMENTS;
	}
	gszKernalRemotePath = szPath;
	gszKernalRemoteArguments = szArguments;
	KernalOnFileStack(KernalReadRemoteJob);
	if (guiKernalRemoteResult != KERNAL_PROCESS_NONE)
	{
		return guiKernalRemoteResult;
	}
	puiBytes = gpuiKernalRemoteBytes;

	guiKernalRemoteStarts++;
	psRemote = &gasKernalRemotes[i];
	memset(psRemote, 0, sizeof(SKernalRemoteProgram));
	psRemote->uiTag = (uint16)(((uint16)guiKernalRemoteStarts << 8) | i);
	psRemote->uiState = KERNAL_REMOTE_STARTING;
	psRemote->uiParent = KernalCurrentProcess();
	psRemote->uiProcessor = uiProcessor;
	memset(&sMessage, 0, sizeof(SKernalMessage));
	sMessage.uiType = KERNAL_MESSAGE_RUN_PROGRAM;
	sMessage.uiTag = psRemote->uiTag;
	KernalPutLong(sMessage.auiData, (uint32)puiBytes);
	KernalPutLong(&sMessage.auiData[4], guiKernalRemoteSize);
	sMessage.auiData[10] = uiFlags;
	if (!KernalSendMessage(uiProcessor, &sMessage))
	{
		psRemote->uiState = KERNAL_REMOTE_FREE;
		KernalMainFree(puiBytes);
		return KERNAL_PROCESS_NO_PROCESSOR;
	}

	uiStart = guiKernalTicks;
	while ((psRemote->uiState == KERNAL_REMOTE_STARTING) && (guiKernalTicks - uiStart < KERNAL_FORWARD_TICKS))
	{
		KernalSleepForEventOrTicks(KERNAL_FORWARD_TICKS - (guiKernalTicks - uiStart));
	}
	if (psRemote->uiState == KERNAL_REMOTE_STARTING)
	{
		psRemote->uiState = KERNAL_REMOTE_FREE;
		return KERNAL_PROCESS_NO_PROCESSOR;
	}
	KernalMainFree(puiBytes);
	uiResult = psRemote->uiStarted;
	if (uiResult != KERNAL_PROCESS_NONE)
	{
		psRemote->uiState = KERNAL_REMOTE_FREE;
		return uiResult;
	}
	*puiProgram = (uint16)(((uint16)uiProcessor << KERNAL_PROGRAM_PROCESSOR_SHIFT) | psRemote->uiProcess);
	return KERNAL_PROCESS_NONE;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0's wait call for a program the caller started on a satellite
// (KernalStartRemote), as KernalWaitForProcess waits for one of its own.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalWaitForRemote(uint16 uiProgram, uint32 uiTicks, uint16* puiExitCode)
{
	SKernalRemoteProgram*	psRemote;
	uint32					uiStart;
	uint8					i;

	psRemote = NULL;
	for (i = 0; i < KERNAL_MAX_REMOTE_PROGRAMS; i++)
	{
		if (((gasKernalRemotes[i].uiState == KERNAL_REMOTE_RUNNING) || (gasKernalRemotes[i].uiState == KERNAL_REMOTE_ENDED)) &&
			(gasKernalRemotes[i].uiStarted == KERNAL_PROCESS_NONE) && (gasKernalRemotes[i].uiParent == KernalCurrentProcess()) &&
			(gasKernalRemotes[i].uiProcessor == (uint8)(uiProgram >> KERNAL_PROGRAM_PROCESSOR_SHIFT)) && (gasKernalRemotes[i].uiProcess == (uint8)uiProgram))
		{
			psRemote = &gasKernalRemotes[i];
			break;
		}
	}
	if (psRemote == NULL)
	{
		return KERNAL_PROCESS_NOT_CHILD;
	}
	uiStart = guiKernalTicks;
	for (;;)
	{
		if (psRemote->uiState == KERNAL_REMOTE_ENDED)
		{
			*puiExitCode = psRemote->uiExitCode;
			psRemote->uiState = KERNAL_REMOTE_FREE;
			return psRemote->uiResult;
		}
		if ((uiTicks != KERNAL_WAIT_FOREVER) && (guiKernalTicks - uiStart >= uiTicks))
		{
			return KERNAL_PROCESS_RUNNING;
		}
		if (KernalIsEndAsked())
		{
			return KERNAL_PROCESS_ENDED;
		}
		KernalSleepForEventOrTicks((uiTicks == KERNAL_WAIT_FOREVER) ? KERNAL_WAIT_FOREVER : uiTicks - (guiKernalTicks - uiStart));
	}
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0, from KernalLate (late code, as is everything a forwarded call
// leads to): checks the satellites that are up (KernalCheckMessages),
// loads their boards' drivers (KernalLoadSatelliteDrivers) and starts
// serving them.
//
//////////////////////////////////////////////////////////////////////////
void KernalCheckSatellites(void)
{
	if (gsKernalStatus.uiProcessors != 1)
	{
		KernalStartForwarding();
		KernalCheckMessages();
		gpsKernalShared->pfLoadDriver = KernalSatelliteLoadDriver;
		gpsKernalShared->pfPrograms = KernalSatellitePrograms;
		gpsKernalShared->uiLateReady = 1;
		KernalLoadSatelliteDrivers();
		KernalCheckTables();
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
	KernalInitSatelliteMemory();
	gfKernalAskForBanks = KernalAskForBanks;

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

	KernalStartBuiltInDrivers();
	psBlock = KernalFindBootBlock(false);
	if (psBlock)
	{
		gpsKernalShared = psBlock->psShared;
		memcpy(gauiKernalTableBanks, gpsKernalShared->auiTableBanks, KERNAL_NUM_TABLE_BANKS);
		KernalFixSeldom(gpsKernalShared->uiSeldom);
		KernalSetNmiPointers();
		KernalReportBoards();
	}
	KernalEnableDevice(KERNAL_PROCESSOR_DEVICE_SLOT);
	KERNAL_PROCESSOR_FULL[KERNAL_PROCESSOR_SMALL_REQUEST] = 0;
	KernalInitInterrupts();

	if (psBlock)
	{
		psBlock->auiUp[KernalProcessorNumber()] = 1;
	}
	gsKernalStatus.uiState = KERNAL_STATE_SATELLITE;
	KernalSatelliteRun();
}

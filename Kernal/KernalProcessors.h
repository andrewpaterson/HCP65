#ifndef __KERNAL_PROCESSORS_H__
#define __KERNAL_PROCESSORS_H__
#include "BaseLib/PrimitiveTypes.h"
#include "KernalDevices.h"
#include "KernalMemory.h"


//Mainboard Full's three processors (MultiprocessingPlan.txt part C).  Every Processor Board has the same ROM and runs the
//same OS.SYS: MPU0 as the master, MPU1 and MPU2 as satellites, each told which it is by NMI State's D6 and D7 (the
//mainboard's straps; 0 on the Small Mainboard).  MPU0's device 7 is the Processor Full Device, which holds MPU1 and MPU2
//in reset until MPU0 releases them (HCP65Lib/Docs/hcp65/hardware.md); it has no device ROM, so MPU0 finds it by probing
//(KernalIsMainboardFull, Q20).
//
//A satellite can't read the SD card, so MPU0 puts OS.SYS and OS2.SYS in main memory as the boot block before it releases
//them, at a fixed place (Q14): the start of the first memory board's window that kernel mode reaches, the tables' first
//bank (KernalMemory.h), which the tables don't fill until the start up program loads them, after the satellites are up.
//A satellite's boot loader looks for it where the kernal can put it (KernalFindBootBlock: windows 1, 2, 3 and then
//window 0's upper half, the order memory boards are given windows), checks its magic and checksum, copies each part to
//where it runs and starts OS.SYS as MPU0's boot loader does.  Its kernal marks itself up in the block (auiUp), and MPU0
//waits for that, putting a satellite that doesn't answer back in reset (C8).
//Design page: Docs/hcp65/design/kernal.md
#define KERNAL_MAX_PROCESSORS			3
#define KERNAL_NMI_STATE_ADDRESS		(KERNAL_REGISTERS + 7)
#define KERNAL_PROCESSOR_SHIFT			6			//NMI State's D6 and D7: which processor reads it.

#define KERNAL_PROCESSOR_DEVICE_SLOT	7			//MPU0's Processor Full Device; MPU1's and MPU2's Processor Small Device.
#define KERNAL_PROCESSOR_FULL_REQUESTS	0			//Read: D0 and D1, MPU1 and MPU2 asking (their Small Devices' requests).
#define KERNAL_PROCESSOR_FULL_RESETS	1			//D0 and D1 hold MPU1 and MPU2 in reset; D2 is MPU3's, which isn't fitted.
#define KERNAL_PROCESSOR_FULL_NMIS		2
#define KERNAL_PROCESSOR_FULL_IRQS		3
#define KERNAL_PROCESSOR_ALL_HELD		0x07		//The resets after a reset.

#define KERNAL_BOOT_BLOCK_MAGIC			0x31423648	//"H6B1".
#define KERNAL_BOOT_BLOCK_PARTS			2			//OS.SYS (from KERNAL_OS_ADDRESS) and OS2.SYS (from KERNAL_LATE_START).
#define KERNAL_BOOT_BLOCK_HEADER		0x100		//The parts' bytes follow it.
#define KERNAL_BOOT_BLOCK_BANKS			4			//At most: the tables' banks (KERNAL_NUM_TABLE_BANKS).
#define KERNAL_SATELLITE_TIMEOUT		512			//Ticks (2 seconds) MPU0 waits for the satellites to be up.
#define KERNAL_PROCESSOR_SMALL_REQUEST	0			//A satellite's Small Device: D0 asks for MPU0's attention.
#define KERNAL_PROCESSOR_SATELLITES		0x03		//The Full Device's bits for MPU1 and MPU2 (bit n - 1 is MPUn's).

//Messages (C3).  A queue in main memory for each direction between each pair of processors, each written by one and
//read by the other, so no atomic instructions are needed (H7): the writer moves uiWrite on after the message is in, the
//reader uiRead after it has taken it.  The 8 bit indices count every message; a queue is full when they are
//KERNAL_MESSAGE_QUEUE_LENGTH apart.
#define KERNAL_MESSAGE_QUEUE_LENGTH		16			//A power of 2.
#define KERNAL_MESSAGE_DATA				12

//Signals.  MPU0 tells a satellite to look at its queues with an NMI (the Full Device's NMIS, the satellite's Break 2); a
//satellite tells MPU0 with its Small Device's request, MPU0's device 7 interrupt, whose handler passes the signal on to
//every satellite with an NMI (decision B: MPU1 and MPU2 have no line between them) and acknowledges it.  The request is
//a level: a satellite counts the times it raised it (auiRaised) and MPU0 notes the count it has seen (auiSeen) before
//its NMI, so the satellite's NMI handler lowers it only once MPU0 has seen every raise.  A signal that is lost (an NMI
//that merged with another) is made up for by each processor looking at its queues on every tick it wakes for.
//
//A board's DMA (the SD Card Board's, a Blitter copy) has main memory in its own processor's slot of the clock, so only
//that processor keeps off main memory meanwhile, as on the Small Mainboard; the others carry on (Q23).
//
//The NMI handler (Start.asm's KernalNmiTick) may come at any time, nested in itself too once it has cleared a source,
//so it uses only A, D and the frame: each NMI takes the next of KERNAL_NMI_SLOTS direct pages at KERNAL_NMI_PAGE (bank
//0's free $C100-$CFFF) for its saved A and D, and a satellite's pages hold the pointer to its own auiSeen.
#define KERNAL_NMI_PAGE					0xC100
#define KERNAL_NMI_SLOTS				4
#define KERNAL_NMI_SLOT_SIZE			0x10
#define KERNAL_NMI_SLOT_A				0			//+0: A, as the NMI found it.
#define KERNAL_NMI_SLOT_D				2			//+2: D.
#define KERNAL_NMI_SLOT_MASK			4			//+4: the sources it is clearing.
#define KERNAL_NMI_SLOT_SEEN			8			//+8: &auiSeen[this processor].

//The messages the kernals send (uiType).
#define KERNAL_MESSAGE_PING				1			//Answer with KERNAL_MESSAGE_PONG and the same tag.
#define KERNAL_MESSAGE_PONG				2
#define KERNAL_MESSAGE_PING_OTHER		3			//auiData[0] is a satellite: ping it and tell MPU0 (KERNAL_MESSAGE_OTHER_ANSWERED).
#define KERNAL_MESSAGE_OTHER_ANSWERED	4			//auiData[0] answered the ping.
#define KERNAL_MESSAGE_BUSY				5			//auiData[0] not 0: keep writing main memory (auiBusy) until it is 0.
#define KERNAL_MESSAGE_CALL				6			//To MPU0: run the call in the sender's SKernalForwardedCall (C4).
#define KERNAL_MESSAGE_CALL_DONE		7			//Its answer, the same tag: auiData[0] not 0 if it ran.
#define KERNAL_MESSAGE_CHECK_CALL		8			//MPU0's check: forward calls with the main memory at auiData[0-3].
#define KERNAL_MESSAGE_CHECK_CALLED		9			//Their answer: auiData[0] not 0 if the calls ran, [1-4] the size found.
#define KERNAL_MESSAGE_LOAD_DRIVER		10			//To a satellite: load socket 16 + auiData[0]'s driver from its board's file.
#define KERNAL_MESSAGE_DRIVER_LOADED	11			//Its answer: auiData[0-1] the KERNAL_LOAD_* result.
#define KERNAL_MESSAGE_ASK_BANKS		12			//To MPU0: give the sender auiData[0] banks for its pool (C9).
#define KERNAL_MESSAGE_GIVE_BANKS		13			//Its answer: auiData[0] banks given, [1] on their numbers.
#define KERNAL_MESSAGE_LOAD_TABLES		14			//To MPU0: load the maths tables, if they aren't (C13).
#define KERNAL_MESSAGE_TABLES_LOADED	15			//Its answer: auiData[0-1] the KERNAL_RESULT_*.
#define KERNAL_MESSAGE_CHECK_TABLES		16			//MPU0's check, to a satellite: load the tables through MPU0,
#define KERNAL_MESSAGE_TABLES_CHECKED	17			//and answer with the result in auiData[0], the tables' banks from [1].

//Boards (C5, C8).  A satellite starts its boards' built in drivers itself and describes each of its sockets in the
//shared area (SKernalSharedBoard); MPU0 reads each driver file the others name from the card into main memory and
//sends it to the satellite (KERNAL_MESSAGE_LOAD_DRIVER), which loads it as from the card.  MPU0's list of boards
//(KernalDeviceInfo) has its own, then each satellite's that is up: one not fitted, or not answering at start, is left
//out, and so are its boards.
#define KERNAL_SATELLITE_FIRST_SLOT		16			//MPU1's and MPU2's sockets are 16 and 17.
#define KERNAL_SATELLITE_NUM_SLOTS		2

//Forwarded calls (C4).  A call for something MPU0 owns (the files) goes to it as KERNAL_MESSAGE_CALL, with the
//caller's remap page and registers in the sender's SKernalForwardedCall; MPU0 puts the page in its own page for that
//satellite (KERNAL_FORWARD_PROCESS_ID, A1's two kept pages), runs the ordinary call as that process
//(KernalRunForwardedCall), so the copies to and from the caller's memory work unchanged, and answers with
//KERNAL_MESSAGE_CALL_DONE.  The caller's banks stay mapped and allocated until the answer.  A kernel mode caller (a
//satellite's kernal) passes its arguments and buffers in main memory, never in its own MPU RAM
//(KernalForwardKernalCall).  One call at a time from each satellite.
#define KERNAL_FORWARD_PROCESS_ID		0xEF		//+ n: MPUn's calls run as process $F0 or $F1 on MPU0.
#define KERNAL_FORWARD_TICKS			2560		//A forwarded call that isn't answered in 10 seconds fails.

//What MPU0's check of the messages found (SKernalStatus' uiMessages).
#define KERNAL_MESSAGES_PONG			0x0001		//<< n: MPUn answered a ping.
#define KERNAL_MESSAGES_RELAYED			0x0008		//MPU1 and MPU2 pinged each other through MPU0.
#define KERNAL_MESSAGES_WROTE			0x0010		//<< n: MPUn wrote main memory throughout MPU0's DMA.
#define KERNAL_MESSAGES_CALLED			0x0100		//<< n: MPUn's forwarded file calls found what MPU0 finds.
#define KERNAL_MESSAGES_HEAP			0x1000		//<< n: MPUn's main memory heap, from its pool, ran its calls and
													//asked MPU0 for more banks when it needed them (C9).


struct SKernalShared;


struct SKernalBootPart
{
	uint32	uiAddress;		//Where it runs (the satellite's MPU RAM).
	uint32	uiOffset;		//From the block's start.
	uint32	uiSize;
};


//At the boot block's start: its parts' bytes follow it.  uiSum is the parts' bytes added up, as KernalBootBlockSum adds
//them.  The magic is written last and cleared once the satellites are up.
struct SKernalBootBlock
{
	uint32			uiMagic;
	uint16			uiSum;
	uint16			uiNumParts;
	SKernalBootPart	asParts[KERNAL_BOOT_BLOCK_PARTS];
	volatile uint8	auiUp[KERNAL_MAX_PROCESSORS];	//A satellite's kernal sets its own to 1 once it is up.
	SKernalShared*	psShared;				//The messages' queues and signals.
};


struct SKernalMessage
{
	uint8	uiType;			//KERNAL_MESSAGE_*.
	uint8	uiFrom;			//The processor that sent it.
	uint16	uiTag;			//The sender's, given back in an answer.
	uint8	auiData[KERNAL_MESSAGE_DATA];
};


struct SKernalMessageQueue
{
	volatile uint8	uiWrite;
	volatile uint8	uiRead;
	SKernalMessage	asMessages[KERNAL_MESSAGE_QUEUE_LENGTH];
};


struct SKernalSharedBoard
{
	uint8				uiState;			//KERNAL_DEVICE_* as the satellite's scan found its socket.
	uint8				uiRevision;
	uint8				uiLoaded;			//Its driver came from a file.
	volatile uint8		uiNumUnits;			//Its driver's, 0 while it has none.
	char				szName[DEVICE_ROM_NAME_LENGTH];
	char				szManufacturer[DEVICE_ROM_MAKER_LENGTH];
	char				szDriverFile[DEVICE_ROM_DRIVER_LENGTH];
	uint32				uiFile;				//MPU0's: the driver file it read into main memory for KERNAL_MESSAGE_LOAD_DRIVER,
	uint32				uiFileSize;			//and its size.
};


struct SKernalForwardedCall
{
	uint8			auiPage[256];	//The caller's remap page: entry n is the physical bank its bank n is.
	uint16			uiA;			//The registers, given and given back.
	uint16			uiX;
	uint16			uiY;
	uint8			uiCall;			//KERNAL_CALL_*.
};


//In main memory (MPU0's KernalMainMalloc), where every processor reaches it at the same address.
struct SKernalShared
{
	volatile uint8		auiRaised[KERNAL_MAX_PROCESSORS];	//Written by each satellite.
	volatile uint8		auiSeen[KERNAL_MAX_PROCESSORS];		//Written by MPU0.
	volatile uint16		auiBusy[KERNAL_MAX_PROCESSORS];		//KERNAL_MESSAGE_BUSY's writes.
	SKernalForwardedCall	asCalls[KERNAL_MAX_PROCESSORS];	//Each satellite's forwarded call.
	SKernalSharedBoard	aasBoards[KERNAL_MAX_PROCESSORS][KERNAL_SATELLITE_NUM_SLOTS];	//[Satellite][Socket - 16].
	uint8				auiTableBanks[KERNAL_NUM_TABLE_BANKS];	//MPU0's maths tables' banks, which every processor maps (C13).
	void				(*pfLoadDriver)(SKernalMessage* psMessage);	//What a satellite runs for KERNAL_MESSAGE_LOAD_DRIVER: late code, with
																	//the driver loader it uses, at the same address on every processor;
																	//a satellite runs no late code of its own to find it, so MPU0's sets it.
	SKernalMessageQueue	aasQueues[KERNAL_MAX_PROCESSORS][KERNAL_MAX_PROCESSORS];	//[From][To].
};


//Which processor this is: 0 (MPU0, the master, and the Small Mainboard's) to 2.
inline uint8 KernalProcessorNumber(void)
{
	return (uint8)(*(volatile uint8*)KERNAL_NMI_STATE_ADDRESS >> KERNAL_PROCESSOR_SHIFT);
}


SKernalBootBlock*	KernalFindBootBlock(bool bSum);
uint16				KernalBootBlockSum(SKernalBootBlock* psBlock);
void				KernalStartSatellites(void);
void				KernalSatellite(void);
bool				KernalSendMessage(uint8 uiTo, SKernalMessage* psMessage);
bool				KernalReceiveMessage(uint8 uiFrom, SKernalMessage* psMessage);
void				KernalServeMessages(void);
void				KernalCheckSatellites(void);
SKernalSharedBoard*	KernalSatelliteBoard(uint16 uiIndex, uint16* puiSlot);
bool				KernalForwardCall(uint8 uiCall, const uint8* puiPage, uint16* puiA, uint16* puiX, uint16* puiY);
bool				KernalForwardKernalCall(uint8 uiCall, uint8* puiArguments, uint16* puiA, uint16* puiX);
bool				KernalAskForBanks(uint16 uiCount);
uint16				KernalAskForTables(void);

extern "C" volatile uint8	gbKernalSignalled;		//Not 0: a signal came; the queues are looked at.
extern "C" uint8			guiKernalRaised;		//A satellite's raises of its request (SKernalShared's auiRaised).
extern void					(*gfKernalServeMessages)(void);	//MPU0's KernalServeMessages once the satellites are checked, NULL
																//before: the scheduler calls it through this, so that
																//only the late code leads to the calls it runs.


#endif // __KERNAL_PROCESSORS_H__

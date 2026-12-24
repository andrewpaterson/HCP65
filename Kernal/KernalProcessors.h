#ifndef __KERNAL_PROCESSORS_H__
#define __KERNAL_PROCESSORS_H__
#include "BaseLib/PrimitiveTypes.h"
#include "KernalDevices.h"
#include "KernalMemory.h"
#include "KernalCopyShare.h"
#include "Kernal.h"


//Mainboard Full's three processors.  Every Processor Board has the same ROM and runs the same OS.SYS: MPU0 as the master,
//MPU1 and MPU2 as satellites, each told which it is by NMI State's D6 and D7 (the mainboard's straps; 0 on the Small
//Mainboard).  MPU0's device 7 is the Processor Full Device, which holds MPU1 and MPU2 in reset until MPU0 releases them
//(HCP65Lib/Docs/hcp65/hardware.md); it has no device ROM, so MPU0 finds it by probing (KernalIsMainboardFull, Q20).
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
//0's $C100-$C1FF) for its saved A and D, and a satellite's pages hold the pointer to its own auiSeen.  A satellite with a
//Blitter or Graphics Board then makes the copies MPU0 has for it there (KernalCopyShare.h), with X and Y too.
#define KERNAL_NMI_PAGE					0xC100
#define KERNAL_NMI_SLOTS				4
#define KERNAL_NMI_SLOT_SIZE			0x10
#define KERNAL_NMI_SLOT_A				0			//+0: A, as the NMI found it.
#define KERNAL_NMI_SLOT_D				2			//+2: D.
#define KERNAL_NMI_SLOT_MASK			4			//+4: the sources it is clearing.
#define KERNAL_NMI_SLOT_SEEN			8			//+8: &auiSeen[this processor].
#define KERNAL_NMI_SLOT_CLAIM			12			//+12: register 4 (bank 0 claimed) as the NMI found it.

//The messages the kernals send (uiType).
#define KERNAL_MESSAGE_PING				1			//Answer with KERNAL_MESSAGE_PONG and the same tag.
#define KERNAL_MESSAGE_PONG				2
#define KERNAL_MESSAGE_PING_OTHER		3			//auiData[0] is a satellite: ping it and tell MPU0 (KERNAL_MESSAGE_OTHER_ANSWERED).
#define KERNAL_MESSAGE_OTHER_ANSWERED	4			//auiData[0] answered the ping.
#define KERNAL_MESSAGE_BUSY				5			//auiData[0] not 0: keep writing main memory (auiBusy) until it is 0.
#define KERNAL_MESSAGE_CALL				6			//Run the call in the sender's SKernalForwardedCall (C4, C5).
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
#define KERNAL_MESSAGE_RUN_PROGRAM		18			//To a satellite: run the executable at auiData[0-3], auiData[4-7] bytes,
													//its path after them, with the argument auiData[8-9] (C1, C10).
#define KERNAL_MESSAGE_PROGRAM_STARTED	19			//Its answer, the same tag: auiData[0-1] the KERNAL_PROCESS_* result, [2] its ID.
#define KERNAL_MESSAGE_PROGRAM_ENDED	20			//To MPU0, its tag: auiData[0-1] the result, [2-3] the exit code.
#define KERNAL_MESSAGE_PROCESS_ENDED	21			//Process auiData[1] of processor auiData[0] ended: close its handles (C6).
#define KERNAL_MESSAGE_ASK_LOAD			22			//To a satellite: how busy is it (KernalLoad, C10)?
#define KERNAL_MESSAGE_LOAD				23			//Its answer: auiData[0].
#define KERNAL_MESSAGE_SHARE			24			//To MPU0: make a shared block of auiData[0] banks, the sender mapping it (C11).
#define KERNAL_MESSAGE_MAP_SHARED		25			//To MPU0: the sender maps shared block auiData[0] too.
#define KERNAL_MESSAGE_SHARED			26			//The answer to either: auiData[0-3] the KERNAL_PROCESS_* result, [4] the block.
#define KERNAL_MESSAGE_UNMAP_SHARED		27			//To MPU0: the sender maps shared block auiData[0] no more.
#define KERNAL_MESSAGE_FOREGROUND		28			//To MPU0: the sender's process auiData[0] gives the foreground to its child [1] (C12).
#define KERNAL_MESSAGE_MAP_BANKS		29			//To a satellite: map a board's auiData[2] banks from physical bank [1] in its
													//process [0] (KernalMapDeviceBanks).
#define KERNAL_MESSAGE_UNMAP_BANKS		30			//To a satellite: take them out again, from address [4-7].
#define KERNAL_MESSAGE_BANKS_DONE		31			//The answer to either: auiData[0-3] the KERNAL_PROCESS_* result, [4-7] the address.

//Boards (C5, C8).  A satellite starts its boards' built in drivers itself and describes each of its sockets in the
//shared area (SKernalSharedBoard); MPU0 reads each driver file the others name from the card into main memory and
//sends it to the satellite (KERNAL_MESSAGE_LOAD_DRIVER), which loads it as from the card.  MPU0's list of boards
//(KernalDeviceInfo) has its own, then each satellite's that is up: one not fitted, or not answering at start, is left
//out, and so are its boards.
#define KERNAL_SATELLITE_FIRST_SLOT		16			//MPU1's and MPU2's sockets are 16 and 17.
#define KERNAL_SATELLITE_NUM_SLOTS		2

//Programs on the satellites (C1, C10).  A satellite runs the scheduler once MPU0 first sends it a program: its kernal's
//main is the scheduler's kernal context, serving messages between its processes' turns.  MPU0's start call may name a
//processor (HCP65User.h's KERNAL_START_ON): MPU0 reads the executable into main memory and sends it
//(KERNAL_MESSAGE_RUN_PROGRAM), and the satellite loads it from there as a process of its kernal's, whose end it tells
//MPU0 (KERNAL_MESSAGE_PROGRAM_ENDED).  MPU0 keeps each such program in its table of remote programs (SKernalRemoteProgram)
//for its parent to wait for: the program's ID is its processor's number above KERNAL_PROGRAM_PROCESSOR_SHIFT and its
//ID on that processor below.  A satellite's processes' file calls go to MPU0 (C4); their other calls run on it.
#define KERNAL_MAX_REMOTE_PROGRAMS		8			//MPU0: the satellites' programs it started at once.
#define KERNAL_REMOTE_FREE				0			//SKernalRemoteProgram's uiState.
#define KERNAL_REMOTE_STARTING			1			//Sent, the satellite's answer not yet come.
#define KERNAL_REMOTE_RUNNING			2
#define KERNAL_REMOTE_ENDED				3			//Its result and exit code wait for its parent (KernalWaitForRemote).

//Forwarded calls (C4).  A call for something MPU0 owns (the files) goes to it as KERNAL_MESSAGE_CALL, with the
//caller's remap page and registers in the sender's SKernalForwardedCall; MPU0 puts the page in its own page for that
//satellite (KERNAL_FORWARD_PROCESS_ID, A1's two kept pages), runs the ordinary call as that process
//(KernalRunForwardedCall), so the copies to and from the caller's memory work unchanged, and answers with
//KERNAL_MESSAGE_CALL_DONE.  The caller's banks stay mapped and allocated until the answer.  A kernel mode caller (a
//satellite's kernal) passes its arguments and buffers in main memory, never in its own MPU RAM
//(KernalForwardKernalCall).  One call at a time from each satellite.
#define KERNAL_FORWARD_PROCESS_ID		0xEF		//+ n: MPUn's calls run as process $F0 or $F1 on MPU0.
#define KERNAL_FORWARD_TICKS			2560		//A forwarded call that isn't answered in 10 seconds fails.
#define KERNAL_FORWARD_WAIT_TICKS		1			//A wait on another processor's board asks again this often.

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


//MPU0's record of a program it started on a satellite.
struct SKernalRemoteProgram
{
	uint16	uiTag;			//The messages', its index and a count of the table's starts above.
	uint8	uiState;		//KERNAL_REMOTE_*.
	uint8	uiParent;		//The process on MPU0 that started it.
	uint8	uiProcessor;
	uint8	uiProcess;		//Its ID on the satellite.
	uint16	uiStarted;		//The satellite's KERNAL_PROCESS_* result of loading it.
	uint16	uiResult;		//How it ended (KernalWaitForProcess's result) and its exit code.
	uint16	uiExitCode;
};


struct SKernalForwardedCall
{
	uint8			auiPage[256];	//The caller's remap page: entry n is the physical bank its bank n is.
	uint16			uiA;			//The registers, given and given back.
	uint16			uiX;
	uint16			uiY;
	uint8			uiCall;			//KERNAL_CALL_*.
	uint16			uiCaller;		//Whose call: its processor above KERNAL_DEVICE_PROCESSOR_SHIFT and its process (C6),
	uint8			uiFlags;		//and its KERNAL_PROCESS_* flags (KernalCallerFlags: whether it shares the console, C12).
};


//In main memory (MPU0's KernalMainMalloc), where every processor reaches it at the same address.
struct SKernalShared
{
	volatile uint8		auiRaised[KERNAL_MAX_PROCESSORS];	//Written by each satellite.
	volatile uint8		auiSeen[KERNAL_MAX_PROCESSORS];		//Written by MPU0.
	volatile uint16		auiBusy[KERNAL_MAX_PROCESSORS];		//KERNAL_MESSAGE_BUSY's writes.
	SKernalForwardedCall	asCalls[KERNAL_MAX_PROCESSORS];	//Each processor's forwarded call, one at a time.
	SKernalSharedBoard	aasBoards[KERNAL_MAX_PROCESSORS][KERNAL_SATELLITE_NUM_SLOTS];	//[Satellite][Socket - 16].
	uint8				auiTableBanks[KERNAL_NUM_TABLE_BANKS];	//MPU0's maths tables' banks, which every processor maps (C13).
	uint32				uiSeldom;				//Where MPU0 put the seldom code (KernalLoadSeldom): one copy, which every processor
												//runs, as it is only text and rodata; each fixes its own trampolines to it.
	void				(*pfLoadDriver)(SKernalMessage* psMessage);	//What a satellite runs for KERNAL_MESSAGE_LOAD_DRIVER: late code (the
																	//driver loader it calls is seldom), at the same address on every processor;
																	//a satellite runs no late code of its own to find it, so MPU0's sets it.
	void				(*pfPrograms)(SKernalMessage* psMessage);	//Late code too: what a satellite's kernal context runs for a
																	//KERNAL_MESSAGE_RUN_PROGRAM, and with NULL to tell MPU0 of its
																	//processes that have ended.
	volatile uint8		uiLateReady;		//Set once MPU0 has set the pointers above: a satellite polls this byte, never a
											//pointer MPU0 may be half way through writing.
	SKernalMessageQueue	aasQueues[KERNAL_MAX_PROCESSORS][KERNAL_MAX_PROCESSORS];	//[From][To].
	uint8				auiSharedOwners[KERNAL_NUM_BANKS];			//MPU0's: the shared block each physical bank is, 0 if none (C11),
	uint8				auiSharedSizes[KERNAL_MAX_SHARED_BLOCKS];	//and each block's banks.
	volatile uint16		uiForeground;		//MPU0's: the program with the console's foreground (KernalForegroundID, C12).
	volatile uint8		auiCopies[KERNAL_MAX_PROCESSORS];	//Each satellite's: what its boards can copy (KERNAL_COPIES_PLAIN).
	SKernalCopyQueue	aasCopies[KERNAL_MAX_PROCESSORS][KERNAL_MAX_PROCESSORS];	//[From][To] (KernalCopyShare.h).
};

extern SKernalShared*	gpsKernalShared;		//NULL until MPU0 makes it; a satellite reads it from the boot block.


//Which processor this is: 0 (MPU0, the master, and the Small Mainboard's) to 2.  Not inline: its 43 copies were
//1.2KB (2026-12-10).
KERNAL_NO_INLINE uint8 KernalProcessorNumber(void);


SKernalBootBlock*	KernalFindBootBlock(bool bSum);
uint16				KernalBootBlockSum(SKernalBootBlock* psBlock);
bool				KernalStartSatellites(void);	//Seldom code: only once OS3.SYS is loaded.
extern "C" void		KernalRequestInterrupt(void* pvContext);	//MPU0's device 7 handler.
void				KernalSatellite(void);
void				KernalPulse(uint8 uiBits);
void				KernalLoseSatellites(uint8 uiBits);
bool				KernalSendMessage(uint8 uiTo, SKernalMessage* psMessage);
bool				KernalReceiveMessage(uint8 uiFrom, SKernalMessage* psMessage);
void				KernalServeMessages(void);
void				KernalCheckSatellites(void);
SKernalSharedBoard*	KernalSatelliteBoard(uint16 uiIndex, uint16* puiSlot);
bool				KernalForwardCall(uint8 uiTo, uint8 uiCall, const uint8* puiPage, uint16* puiA, uint16* puiX, uint16* puiY, uint32 uiTicks);
void				KernalTellProcessEnded(uint8 uiProcess);
uint8				KernalPlaceProgram(void);
void				KernalPublishShared(uint8 uiShared, uint8 uiBanks);
uint16				KernalAskDeviceBanks(uint8 uiType, uint8 uiOwner, uint8 uiPhysical, uint16 uiBanks, uint32* puiAddress);
uint16				KernalAskShared(uint8 uiType, uint8 uiData, uint8* puiShared);
void				KernalLeaveShared(uint8 uiShared);
bool				KernalForwardKernalCall(uint8 uiCall, uint8* puiArguments, uint16* puiA, uint16* puiX);
bool				KernalAskForBanks(uint16 uiCount);
uint16				KernalAskForTables(void);
void				KernalForwardMain(void);
uint16				KernalStartRemote(const char* szPath, const char* szArguments, uint8 uiFlags, uint8 uiProcessor, uint16* puiProgram);
void				KernalTellForeground(uint8 uiParent, uint8 uiChild);
bool				KernalIsRemoteRunning(uint16 uiProgram);
uint16				KernalWaitForRemote(uint16 uiProgram, uint32 uiTicks, uint16* puiExitCode);

extern "C" volatile uint8	gbKernalSignalled;		//Not 0: a signal came; the queues are looked at.
extern "C" uint8			guiKernalRaised;		//A satellite's raises of its request (SKernalShared's auiRaised).
extern void					(*gfKernalServeMessages)(void);	//MPU0's KernalServeMessages once the satellites are checked, NULL
																//before: the scheduler calls it through this, so that
																//only the late code leads to the calls it runs.


#endif // __KERNAL_PROCESSORS_H__

#ifndef __KERNAL_MEMORY_H__
#define __KERNAL_MEMORY_H__
#include "BaseLib/PrimitiveTypes.h"
#include "UserLib/HCP65User.h"


//The kernal's memory.  Its heap (malloc) is MPU RAM's bank 6, below the remap table: it is always there.  Drivers go in
//MPU RAM from the end of the kernal's bss up to it.  Main memory is the memory boards' (HCP65Lib/Docs/hcp65/devices.md,
//Main memory): each one found gets the next window, 1, 2, 3 then 0 (after the private boards have theirs, from 3 down),
//through the main memory channel's registers.  Window 0's lower 2MB, physical banks $01 to $1F, kernel mode can't reach:
//they are low banks, only ever a process's heap, given once no other is free and reached through the copier
//(KernalCopier.h, LowBanksPlan.txt); bank 0 is never given.  Of the banks the rest give, the kernal
//keeps KERNAL_NUM_TABLE_BANKS for the maths tables and banks for its main memory heap (KernalMainMalloc: what the SD
//Card Board's DMA must reach, and a driver's memory that is too big for MPU RAM), from $200000 up, where kernel mode
//reaches main memory; processes get the rest.  With one board (window 1) the tables are banks $40 to $43, the heap's
//first bank $7F and processes $44 up.
//
//The main memory heap is a CBankMallocator (BaseLib/BankMallocator.h): when it hasn't room for what is asked, it takes
//banks no process has, from the top of main memory down (processes are given theirs from the bottom up), and gives
//them back once nothing is allocated in them, but one that it keeps as a spare.  Memory of up to a bank (less a
//little) is always in one bank; more takes a run of neighbouring banks.
#define KERNAL_MPU_HEAP_START		0x060000
#define KERNAL_MPU_HEAP_END			0x070000	//KERNAL_REMAP_TABLE.
#define KERNAL_MAIN_MEMORY_BANK		0x20		//Kernel mode reaches main memory from here ($200000).
#define KERNAL_NUM_BANKS			256
#define KERNAL_NUM_TABLE_BANKS		4			//The maths tables boot.exe loads (UserMathTables.asm: MathMult 128KB, then
												//INVERT's upper half 128KB).  Physically they are the first four free
												//banks of main memory (KernalInitMainMemory: $40-$43 with one board);
#define KERNAL_TABLES_USER_BANK		0xFB		//a process sees them at $FB0000-$FEFFFF, above its heap (a different number).
#define KERNAL_BANK_SIZE			0x10000

#define KERNAL_MEMORY_CHANNEL		0x108000	//Device 1's registers (written directly, not decoded).

//What a physical main memory bank is (gauiKernalBanks).
#define KERNAL_BANK_ABSENT			0			//No chip answers it (or it is bank 0, which a remap page can't name).
#define KERNAL_BANK_PROCESS			1			//For processes.
#define KERNAL_BANK_TABLES			2
#define KERNAL_BANK_HEAP			3			//The first bank of a region of the main memory heap,
#define KERNAL_BANK_HEAP_MORE		4			//and the region's banks after it.
#define KERNAL_BANK_LOW				5			//Below KERNAL_MAIN_MEMORY_BANK: only a process's heap (KernalMapHeapBanks).
#define KERNAL_BANK_COPIER			6			//The copier's (KernalCopier.h), taken only when there are low banks.
#define KERNAL_BANK_SATELLITE		7			//MPU0's: in MPU1's pool (C9), and KERNAL_BANK_SATELLITE + 1 in MPU2's.
#define KERNAL_BANK_SELDOM			9			//MPU0's: the seldom code, OS3.SYS (KernalLoadSeldom), which every processor runs.

//Mainboard Full (MultiprocessingPlan.txt C9): MPU0 keeps the tables of main memory's banks, and gives each satellite a
//pool of banks when it asks (KernalGiveSatelliteBanks), at least KERNAL_POOL_BANKS at a time.  A satellite's tables
//have only its pool's banks, KERNAL_BANK_PROCESS until it uses them; its main memory heap is its own, from them, and
//when the heap has no room KernalMainMalloc asks MPU0 for more (KernalAskForBanks) and tries again.  A satellite keeps
//the banks it is given.
#define KERNAL_POOL_BANKS			4

//KernalMainMalloc's bOneBank.
#define KERNAL_MAIN_ANY_BANKS		false		//The memory may cross from a bank into the next.
#define KERNAL_MAIN_ONE_BANK		true		//It is all in one bank (no more than one bank can be asked for): what is
												//read through a 16 bit index, or by a board that doesn't count past a bank.


//Shared memory (MultiprocessingPlan.txt A8): a block of whole banks of main memory that several processes map, each at
//a bank of its heap it chooses.  A shared block's banks are owned by the block, not a process: their owner
//(gauiKernalBankOwners) is the block's ID, 1 to KERNAL_MAX_SHARED_BLOCKS (HCP65User.h), which no process ID is; its
//banks are the physical banks with that owner, lowest first.  The block is freed when the last process mapping it
//unmaps it or ends.
extern uint8	gauiKernalBanks[KERNAL_NUM_BANKS];
extern uint8	gauiKernalBankOwners[KERNAL_NUM_BANKS];	//The process ID a physical bank is given to, the shared block's
														//ID if it is shared, 0 if none.
extern uint8	gauiKernalSharedMaps[KERNAL_MAX_SHARED_BLOCKS];	//The processes mapping each shared block, 0 if it is free,
extern uint8	gauiKernalSharedBanks[KERNAL_MAX_SHARED_BLOCKS];	//and how many banks it has.
extern uint8	gauiKernalTableBanks[KERNAL_NUM_TABLE_BANKS];
extern uint16	guiKernalProcessBanks;		//The banks that are KERNAL_BANK_PROCESS,
extern uint16	guiKernalFreeBanks;			//and those of them no process has (kept by KernalSetBankUse and Owner).
extern uint16	guiKernalLowBanks;			//The same of KERNAL_BANK_LOW's.
extern uint16	guiKernalFreeLowBanks;
extern uint8	guiKernalCopierBank;		//KERNAL_BANK_COPIER's, 0 without low banks.


extern "C" void	KernalInitHeap(void);
bool			KernalInitMainMemory(void);
void			KernalInitSatelliteMemory(void);
extern bool		(*gfKernalAskForBanks)(uint16 uiCount);	//A satellite's KernalAskForBanks (KernalProcessors.h), NULL on MPU0
														//and in the boot loader, which have no pool.
uint8			KernalGiveSatelliteBanks(uint8 uiProcessor, uint8 uiCount, uint8* puiBanks);
uint16			KernalNumMainBanks(void);
bool			KernalIsBankFree(uint16 uiPhysical);
void			KernalSetBankUse(uint16 uiPhysical, uint8 uiUse);
void			KernalSetBankOwner(uint16 uiPhysical, uint8 uiProcess);
bool			KernalFindFreeBank(uint16* puiPhysical);
bool			KernalFindFreeLowBank(uint16* puiPhysical);
bool			KernalTakeBanks(uint8 uiUse, uint16 uiCount, uint8* puiFirst);
void			KernalGiveBackBanks(uint8* puiPage, uint16 uiFirst, uint16 uiBanks, uint8 uiProcess);
void*			KernalMainMalloc(uint32 uiBytes, bool bOneBank);
void			KernalMainFree(void* pv);
uint32			KernalMainHeapPeak(void);


#endif // __KERNAL_MEMORY_H__

#ifndef __HCP65_MAIN_MEMORY_H__
#define __HCP65_MAIN_MEMORY_H__
#include "BaseLib/PrimitiveTypes.h"
#include "MicroprocessorLib/Breakpoints.h"


#define HCP65_MAIN_MEMORY_BANKS		256
#define HCP65_MAX_PROCESSORS		3			//The Full Mainboard's MPU0, MPU1 and MPU2.


class CHCP65;
class CHCP65Device;


//Main memory as every processor of a machine sees it (MultiprocessingPlan.txt B1): the memory boards' chips mapped
//bank by bank, the boards whose chips' writes must be seen, Contention, a device's use of the bus, fill mode and the
//physical data watches.  A processor (CHCP65) alone owns one of its own; the Full Mainboard's three share one.
//
//The memory boards are the first processor's: only MPU0's sockets have the window selects (MultiprocessingPlan.txt
//H3), so MapMainMemory reads that processor's main memory channel and sockets.  Contention (the Main Memory Abort
//boards finding two masters on main memory at once, latched by Main Memory Enable) shuts main memory off and reaches
//every processor's NMI (Mainboard Full's ~Contention goes to all three processor sockets); it is cleared only by a
//reset of the machine.
//
//Each processor reaches main memory only in its own slot of the clock (the Triple MPU Clock Generator), and a board
//in a processor's socket masters the main bus in that processor's slot, so a board's DMA meets only the processor
//whose socket it is in (MultiprocessingPlan.txt Q23): SetBusy and IsBusy are per processor.
//
//Each processor counts its own cycles; on one machine they all run on one clock from the same reset, so a device's
//SetBusy in its processor's cycles is compared with any processor's.
//Design page: Docs/hcp65/design/hardware.md
class CHCP65MainMemory
{
protected:
	uint8*				mapuiBanks[HCP65_MAIN_MEMORY_BANKS];			//Each 64KB bank's memory, NULL if no chip answers it.
	CHCP65Device*		mapcWatchedBanks[HCP65_MAIN_MEMORY_BANKS];		//The board that takes each bank's writes, NULL to write it directly.
	uint8				mauiWatchedChips[HCP65_MAIN_MEMORY_BANKS];		//The bank's chip on that board.
	uint8				mauiWatchedBanks[HCP65_MAIN_MEMORY_BANKS];		//The bank within the chip.
	CHCP65*				mapcProcessors[HCP65_MAX_PROCESSORS];
	int					miProcessors;
	CDataWatches		mcPhysicalDataWatches;
	bool				mbContention;
	uint64				mauiBusyUntil[HCP65_MAX_PROCESSORS];	//The cycle a device's use of main memory in each processor's slot ends.
	bool				mbFill;
	uint8				muiFillByte;

public:
	void			Init(void);
	void			Kill(void);
	bool			AddProcessor(CHCP65* pcProcessor);
	int				IndexOf(CHCP65* pcProcessor) const;
	int				NumProcessors(void) const;
	CHCP65*			GetProcessor(int iIndex) const;
	void			Reset(void);

	void			Map(void);
	uint8*			GetBank(uint32 uiBank) const;
	uint8*			At(uint32 uiPhysical) const;
	uint8			Read(uint32 uiPhysical) const;
	void			Write(uint32 uiPhysical, uint8 uiValue);

	void			SetBusy(CHCP65* pcProcessor, uint64 uiUntil);
	bool			IsBusy(CHCP65* pcProcessor, uint64 uiCycle) const;
	void			SetContention(void);
	bool			IsContention(void) const;

	void			SetFill(bool bFill, uint8 uiFillByte);
	bool			IsFill(void) const;
	uint8			GetFillByte(void) const;
	void			FillBank(uint8 uiBank);

	CDataWatches*	GetPhysicalDataWatches(void);
};


#endif // __HCP65_MAIN_MEMORY_H__

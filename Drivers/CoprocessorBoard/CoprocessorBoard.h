#ifndef __COPROCESSOR_BOARD_H__
#define __COPROCESSOR_BOARD_H__
#include "KernalDriver.h"
#include "UserLib/HCP65CoprocessorBoard.h"


//The HCP65 Coprocessor Board's driver: what a program asks of the board's coprocessors (UserLib/HCP65CoprocessorBoard.h).
//Each coprocessor fitted is a unit, opened by one process at a time.  Control resets, runs and stops it; Read and Write
//reach its memory through the board's main memory window while it is stopped; Wait waits for it to touch
//COPROCESSOR_TOUCH_ADDRESS (its INT, the board's interrupt).  Map puts a stopped coprocessor's memory into its process
//(KernalMapDeviceBanks) until Unmap or Close, and Run refuses it meanwhile.  The registers are written as the board's faults need
//(Faults 10): CRun in one write and CAccess in a later one.
class CKernalCoprocessorBoard : public CKernalDriver
{
protected:
	uint32			muiMemory;		//The window's kernel mode address, 0 if the board has none.
	uint8			muiFitted;		//Q0-Q3.
	uint8			muiFlags;		//What was written to Flags and Register.
	uint8			muiRegister;
	uint32			mauiMapped[COPROCESSOR_BOARD_UNITS];	//Where Map put each in its process, 0 if it isn't mapped.
	uint8			mauiLoaded[COPROCESSOR_BOARD_UNITS];	//Each was given a program the debug port was told of (KernalDebugCoprocessor).
	volatile uint8	mauiTouched[COPROCESSOR_BOARD_UNITS];	//Coprocessor n touched COPROCESSOR_TOUCH_ADDRESS since it was run or waited for: a byte
														//each, so the interrupt and the calls each only store.

public:
	uint16	Init(SKernalDevice* psDevice, uint16 uiSlot) override;
	void	Kill(void) override;

	uint16	NumUnits(void) const override;
	void	Interrupt(void) override;

	uint16	Read(uint16 uiUnit, uint32 uiOffset, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone) override;
	uint16	Write(uint16 uiUnit, uint32 uiOffset, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone) override;
	uint16	Control(uint16 uiUnit, uint16 uiCode, uint32 uiValue, uint32* puiResult) override;
	uint16	Wait(uint16 uiUnit, uint32 uiValue, uint16 uiTicks) override;

protected:
	uint16	OpenUnit(uint16 uiUnit) override;
	void	CloseUnit(uint16 uiUnit) override;
	bool	IsWaitOver(uint16 uiUnit, uint32 uiValue) override;

	void	Reset(uint16 uiUnit);
	uint16	Load(uint16 uiUnit, uint32 uiPath, uint32* puiJob);
	uint16	Run(uint16 uiUnit);
	uint16	Map(uint16 uiUnit, uint32* puiAddress);
	void	Unmap(uint16 uiUnit);
	void	Stop(uint16 uiUnit);
	uint16	State(uint16 uiUnit);
	uint8*	Memory(uint16 uiUnit, uint32 uiOffset, uint32 uiLength);
	bool	Copy(uint8* puiMemory, uint32 uiUserAddress, uint32 uiLength, bool bToUser);
	void	WriteRegister(uint8 uiRegister);
	void	WriteFlags(uint8 uiFlags);
};


#define COPROCESSOR_BOARD_MAX_BOARDS		2		//Coprocessor Boards it drives (CoprocessorPlan.txt Q13).
#define COPROCESSOR_BOARD_WINDOW_SIZE		0x400000	//A main memory window.


extern "C" CKernalDriver*	KernalCreateDriver(uint16 uiIndex);


#endif // __COPROCESSOR_BOARD_H__
